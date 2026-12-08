#include "object.h"
#include "backend.h"
#include "depth.h"
#include "math/fun.h"
#include "math/mat4.h"
#include "mesh.h"
#include "render/material.h"
#include "render/texture.h"
#include "renderer.h"
#include "state.h"

#include <math.h>
#include <stdbool.h>
#include <stdlib.h>

// Frustum culling helper function
static int frustum_cull_triangle(Vec4f a, Vec4f b, Vec4f c) {
  // Simple frustum culling - check if all vertices are outside any plane

  // Near plane (z > w)
  if (a.z > a.w && b.z > b.w && c.z > c.w)
    return 1;

  // Far plane (z < -w)
  if (a.z < -a.w && b.z < -b.w && c.z < -c.w)
    return 1;

  // Left plane (x < -w)
  if (a.x < -a.w && b.x < -b.w && c.x < -c.w)
    return 1;

  // Right plane (x > w)
  if (a.x > a.w && b.x > b.w && c.x > c.w)
    return 1;

  // Top plane (y > w)
  if (a.y > a.w && b.y > b.w && c.y > c.w)
    return 1;

  // Bottom plane (y < -w)
  if (a.y < -a.w && b.y < -b.w && c.y < -c.w)
    return 1;

  return 0; // Not culled
}

// One projected vertex in the per-renderer cache: NDC x, y, z and 1/w.
// 16 bytes, so the 2554 vertices of the viking mesh need 41 KB.
typedef struct {
  float x, y, z;
  float invW; // 0 when w is 0: the vertex cannot be projected
} ProjectedVertex;

// Number of vertices the mesh uses: the largest position index + 1.
// Mesh has no vertex count, so it is found once and kept in the Object.
static int object_vertex_count(Object *o) {
  if (o->counted_mesh != o->mesh) {
    int max = -1;
    for (int i = 0; i < o->mesh->indexes_count; i++)
      if (o->mesh->pos_indices[i] > max)
        max = o->mesh->pos_indices[i];
    o->vertex_count = max + 1;
    o->counted_mesh = o->mesh;
  }
  return o->vertex_count;
}

static ProjectedVertex *renderer_vertex_cache(Renderer *r, int count) {
  size_t need = (size_t)count * sizeof(ProjectedVertex);
  if (need > r->vertex_cache_size) {
    free(r->vertex_cache);
    r->vertex_cache = malloc(need);
    r->vertex_cache_size = r->vertex_cache ? need : 0;
  }
  return r->vertex_cache;
}

// Narrows the pixel range [*x0, *x1) of one row to where the edge function
// w + A * (x - minX) is >= 0. Returns false if no pixel of the row is inside.
static inline bool edge_span(int32_t w, int32_t A, int32_t minX, int32_t *x0,
                             int32_t *x1) {
  if (A == 0)
    return w >= 0;
  if (A > 0) {
    if (w < 0) {
      const int32_t k = (-w + A - 1) / A; // first step where it is >= 0
      if (minX + k > *x0)
        *x0 = minX + k;
    }
  } else {
    if (w < 0)
      return false;
    const int32_t k = w / -A; // last step where it is >= 0
    if (minX + k + 1 < *x1)
      *x1 = minX + k + 1;
  }
  return true;
}

static inline Vec3f vec3Scale(Vec3f v, float f) {
  return (Vec3f){v.x * f, v.y * f, v.z * f};
}

static inline Vec3f vec3Add3(Vec3f a, Vec3f b, Vec3f c) {
  return (Vec3f){a.x + b.x + c.x, a.y + b.y + c.y, a.z + b.z + c.z};
}

int object_render(void *this, Mat4 m, Renderer *r) {
  Object *o = this;

  IF_NULL_RETURN(o, RENDER_ERROR);
  IF_NULL_RETURN(r, RENDER_ERROR);

  const Vec2i scrSize = r->framebuffer.size;
  const Mesh *mesh = o->mesh;

  // VIEW MATRIX
  Mat4 v = mat4Inverse(&r->camera_view);
  Mat4 p = r->camera_projection;
  // Model-view matrix: the same for every vertex of the object.
  Mat4 vm = mat4MultiplyM(&v, &m);

  // The depth buffer stores 1/w scaled by the near distance, so that a
  // larger value is a nearer surface, the same order that depth_check()
  // expects. 1/w is linear in screen space, so it interpolates exactly.
  // The NDC z that was stored before is almost constant with this
  // projection (0.169 to 0.172 for a whole scene), so a 16-bit buffer had
  // only about 200 depth steps and surfaces near each other z-fought.
  // depthScale is w at the near plane, so the nearest visible point gets 1.
  Vec4f nearPoint = {0, 0, -mat4NearFromProjection(p), 1};
  nearPoint = mat4MultiplyVec4(&nearPoint, &p);
  const float depthScale = nearPoint.w;

  // 1. Transform and project each vertex once. Before, each triangle
  //    transformed its three vertices again, which is about 4.5 times the
  //    work for a closed mesh (viking: 11484 transforms for 2554 vertices).
  const int vertexCount = object_vertex_count(o);
  ProjectedVertex *pv = renderer_vertex_cache(r, vertexCount);
  if (pv == NULL)
    return RENDER_ERROR;
  for (int i = 0; i < vertexCount; i++) {
    const Vec3f *pos = &mesh->positions[i];
    Vec4f q = {pos->x, pos->y, pos->z, 1};
    q = mat4MultiplyVec4(&q, &vm);
    q = mat4MultiplyVec4(&q, &p);
    if (q.w == 0) {
      pv[i] = (ProjectedVertex){0, 0, 0, 0};
      continue;
    }
    const float invW = 1.0f / q.w;
    pv[i] = (ProjectedVertex){q.x * invW, q.y * invW, q.z * invW, invW};
  }

  // 2. Face normals for the light. The view-space normal of a face is
  //    cross(L*(A-B), L*(A-C)), where L is the linear part of vm. For any
  //    linear L, cross(L*a, L*b) = cof(L) * cross(a, b), so the normal can be
  //    found from the model-space positions with one 3x3 multiply per face,
  //    and no view-space vertex has to be stored. The columns of cof(L) are
  //    cross(c1, c2), cross(c2, c0) and cross(c0, c1), with c0, c1, c2 the
  //    images of the unit axes.
  Vec4f ex = {1, 0, 0, 0}, ey = {0, 1, 0, 0}, ez = {0, 0, 1, 0};
  ex = mat4MultiplyVec4(&ex, &vm);
  ey = mat4MultiplyVec4(&ey, &vm);
  ez = mat4MultiplyVec4(&ez, &vm);
  const Vec3f c0 = {ex.x, ex.y, ex.z};
  const Vec3f c1 = {ey.x, ey.y, ey.z};
  const Vec3f c2 = {ez.x, ez.y, ez.z};
  const Vec3f cof0 = vec3Cross(c1, c2);
  const Vec3f cof1 = vec3Cross(c2, c0);
  const Vec3f cof2 = vec3Cross(c0, c1);
  const Vec3f light = vec3Normalize((Vec3f){-8, 5, 5});

  // Per object: the texture, and whether its size is a power of two, so
  // that the coordinate wrap is a mask instead of a modulo.
  const bool textured = o->material != 0 && o->material->texture != 0;
  const bool hasUV = textured && mesh->textCoord != 0 && mesh->tex_indices != 0;
  const Texture *tex = textured ? o->material->texture : 0;
  const int texW = textured ? tex->size.x : 0;
  const int texH = textured ? tex->size.y : 0;
  const bool texPow2 = textured && texW > 0 && texH > 0 &&
                       (texW & (texW - 1)) == 0 && (texH & (texH - 1)) == 0;

  // The buffers, fetched once instead of once or twice per pixel.
  PingoDepth *zbuf = r->backend->getZetaBuffer(r, r->backend);
  Pixel *fbuf = r->framebuffer.frameBuffer;
  const float halfX = scrSize.x * 0.5f;
  const float halfY = scrSize.y * 0.5f;

  for (int i = 0; i < mesh->indexes_count; i += 3) {
    const ProjectedVertex *a = &pv[mesh->pos_indices[i + 0]];
    const ProjectedVertex *b = &pv[mesh->pos_indices[i + 1]];
    const ProjectedVertex *c = &pv[mesh->pos_indices[i + 2]];

    // A vertex with w = 0 cannot be projected.
    if (a->invW == 0 || b->invW == 0 || c->invW == 0)
      continue;

    // Frustum culling (configurable) works on clip coordinates.
    if (r->enable_frustum_culling) {
      const float aw = 1.0f / a->invW, bw = 1.0f / b->invW, cw = 1.0f / c->invW;
      Vec4f ca = {a->x * aw, a->y * aw, a->z * aw, aw};
      Vec4f cb = {b->x * bw, b->y * bw, b->z * bw, bw};
      Vec4f cc = {c->x * cw, c->y * cw, c->z * cw, cw};
      if (frustum_cull_triangle(ca, cb, cc))
        continue;
    }

    // Triangle is completely behind camera: clip z > 0 for all three.
    // clip z = NDC z * w, and w has the sign of 1/w.
    if (a->z * a->invW > 0 && b->z * b->invW > 0 && c->z * c->invW > 0)
      continue;

    // Backface culling (configurable), before any lighting work.
    if (r->enable_backface_culling) {
      float clocking = isClockWise(a->x, a->y, b->x, b->y, c->x, c->y);
      if (clocking >= 0)
        continue;
    }

    // Compute Screen coordinates
    Vec2i a_s = {(int)(a->x * halfX + halfX), (int)(a->y * halfY + halfY)};
    Vec2i b_s = {(int)(b->x * halfX + halfX), (int)(b->y * halfY + halfY)};
    Vec2i c_s = {(int)(c->x * halfX + halfX), (int)(c->y * halfY + halfY)};

    int32_t area = orient2d(a_s, b_s, c_s);
    if (area == 0)
      continue;
    const float areaInverse = 1.0f / area;

    int32_t minX = MIN(MIN(a_s.x, b_s.x), c_s.x);
    int32_t minY = MIN(MIN(a_s.y, b_s.y), c_s.y);
    int32_t maxX = MAX(MAX(a_s.x, b_s.x), c_s.x);
    int32_t maxY = MAX(MAX(a_s.y, b_s.y), c_s.y);

    minX = MIN(MAX(minX, 0), scrSize.x);
    minY = MIN(MAX(minY, 0), scrSize.y);
    maxX = MIN(MAX(maxX, 0), scrSize.x);
    maxY = MIN(MAX(maxY, 0), scrSize.y);
    if (minX >= maxX || minY >= maxY)
      continue;

    // Light: face normal from the model-space positions (see above).
    const Vec3f *pa = &mesh->positions[mesh->pos_indices[i + 0]];
    const Vec3f *pb = &mesh->positions[mesh->pos_indices[i + 1]];
    const Vec3f *pc = &mesh->positions[mesh->pos_indices[i + 2]];
    const Vec3f n = vec3Cross(vec3fsubV(*pa, *pb), vec3fsubV(*pa, *pc));
    const Vec3f nv =
        vec3Add3(vec3Scale(cof0, n.x), vec3Scale(cof1, n.y), vec3Scale(cof2, n.z));
    // Normalized with one square root and one reciprocal: the ESP32 and
    // other small FPUs have no fast divide.
    const float len2 = vec3Dot(nv, nv);
    const float nDotL = len2 > 0 ? vec3Dot(nv, light) * (1.0f / sqrtf(len2)) : 0;
    float diffuseLight = (1.0f + nDotL) * 0.5f;
    diffuseLight = MIN(1.0f, MAX(diffuseLight, 0.0f));
    // The light as an 8.8 fixed-point factor, for pixelScale() per pixel.
    const uint16_t lightFix = (uint16_t)(diffuseLight * 256.0f + 0.5f);
    const Pixel flatColor = pixelScale(pixelFromUInt8(255), lightFix);

    // Barycentric coordinates at minX/minY corner
    Vec2i minTriangle = {minX, minY};

    int32_t A01 = (a_s.y - b_s.y); // Barycentric coordinates steps
    int32_t B01 = (b_s.x - a_s.x); // Barycentric coordinates steps
    int32_t A12 = (b_s.y - c_s.y); // Barycentric coordinates steps
    int32_t B12 = (c_s.x - b_s.x); // Barycentric coordinates steps
    int32_t A20 = (c_s.y - a_s.y); // Barycentric coordinates steps
    int32_t B20 = (a_s.x - c_s.x); // Barycentric coordinates steps

    int32_t w0_row = orient2d(b_s, c_s, minTriangle);
    int32_t w1_row = orient2d(c_s, a_s, minTriangle);
    int32_t w2_row = orient2d(a_s, b_s, minTriangle);

    // Perspective-correct texturing interpolates u/w, v/w and 1/w linearly in
    // screen space and divides at the end.
    const float invAw = a->invW, invBw = b->invW, invCw = c->invW;
    Vec2f tca = {0, 0}, tcb = {0, 0}, tcc = {0, 0};
    // A mesh need not carry texture coordinates - teapot and pingo do not.
    // Then all three are (0, 0) and the texture gives one solid color.
    if (hasUV) {
      tca = mesh->textCoord[mesh->tex_indices[i + 0]];
      tcb = mesh->textCoord[mesh->tex_indices[i + 1]];
      tcc = mesh->textCoord[mesh->tex_indices[i + 2]];
    }
    tca.x *= invAw;
    tca.y *= invAw;
    tcb.x *= invBw;
    tcb.y *= invBw;
    tcc.x *= invCw;
    tcc.y *= invCw;

    // Every value below is an affine function of the pixel position:
    // value = (w0 * va + w1 * vb + w2 * vc) * k. Along a row, w0, w1 and w2
    // change by constant steps, so each value changes by a constant step
    // too. It is computed exactly at the start of each row and then updated
    // with one addition per pixel, instead of three multiplies.
    //   ndcZ  NDC z, for the near and far clip test
    //   depth 1/w scaled to [0, 1] (see depthScale)
    //   uq,vq texture u/w and v/w, with the same scale as depth, so that
    //         u = uq / depth and v = vq / depth
    const float kz = -areaInverse;
    const float kd = areaInverse * depthScale;
    const float az = a->z, bz = b->z, cz = c->z;
#define PINGO_LERP(w0, w1, w2, va, vb, vc) ((w0) * (va) + (w1) * (vb) + (w2) * (vc))
    const float dzdx = PINGO_LERP(A12, A20, A01, az, bz, cz) * kz;
    const float dddx = PINGO_LERP(A12, A20, A01, invAw, invBw, invCw) * kd;
    const float dudx = PINGO_LERP(A12, A20, A01, tca.x, tcb.x, tcc.x) * kd;
    const float dvdx = PINGO_LERP(A12, A20, A01, tca.y, tcb.y, tcc.y) * kd;

    // Start value for the reciprocal of depthRaw: the exact value at the
    // first vertex, one divide per triangle (see the row loop).
    float iwRow = (textured && invAw != 0) ? 1.0f / (invAw * depthScale) : 0;

    for (int32_t y = minY; y < maxY;
         y++, w0_row += B12, w1_row += B20, w2_row += B01) {
      int32_t w0 = w0_row;
      int32_t w1 = w1_row;
      int32_t w2 = w2_row;
      const int row = y * scrSize.x;

      // Only the pixels inside all three edges.
      int32_t xs = minX, xe = maxX;
      if (!edge_span(w0, A12, minX, &xs, &xe) ||
          !edge_span(w1, A20, minX, &xs, &xe) ||
          !edge_span(w2, A01, minX, &xs, &xe) || xs >= xe)
        continue;
      w0 += A12 * (xs - minX);
      w1 += A20 * (xs - minX);
      w2 += A01 * (xs - minX);

      float ndcZ = PINGO_LERP(w0, w1, w2, az, bz, cz) * kz;
      float depthRaw = PINGO_LERP(w0, w1, w2, invAw, invBw, invCw) * kd;
      float uq = PINGO_LERP(w0, w1, w2, tca.x, tcb.x, tcc.x) * kd;
      float vq = PINGO_LERP(w0, w1, w2, tca.y, tcb.y, tcc.y) * kd;
      // 1 / depthRaw without a divide: two Newton-Raphson steps from the
      // value of the previous row, then one step per pixel from the previous
      // pixel. depthRaw changes by a small fraction between neighbors, so the
      // result stays almost exact. Many CPUs (the ESP32 too) have no fast
      // divide, and the triangles of a detailed mesh are often only a few
      // pixels wide, so even one divide per row costs about one per pixel.
      if (textured) {
        iwRow = iwRow * (2.0f - depthRaw * iwRow);
        iwRow = iwRow * (2.0f - depthRaw * iwRow);
      }
      float iw = iwRow;

      for (int32_t x = xs; x < xe;
           x++, ndcZ += dzdx, depthRaw += dddx, uq += dudx, vq += dvdx) {
        // Clip against the near and far planes with NDC z.
        if (ndcZ < -1.0f || ndcZ > 1.0f)
          continue;

        const float depth = MIN(1.0f, MAX(depthRaw, 0.0f));
        const int pixel_index = x + row;
        if (!depth_test_and_write(zbuf, pixel_index, depth))
          continue;

        if (!textured) {
          fbuf[pixel_index] = flatColor;
          continue;
        }
        if (depthRaw == 0)
          continue;

        iw = iw * (2.0f - depthRaw * iw);
        const float u = uq * iw;
        const float vv = vq * iw;

        // The same wrap as texture_readF(). For a power-of-two size, the mask
        // gives the same result as the modulo with the correction for
        // negative values.
        int sx = (int)(u * texW);
        int sy = (int)(vv * texH);
        if (texPow2) {
          sx &= texW - 1;
          sy &= texH - 1;
        } else {
          sx %= texW;
          sy %= texH;
          if (sx < 0)
            sx += texW;
          if (sy < 0)
            sy += texH;
        }
        const Pixel text = tex->frameBuffer[sx + sy * texW];
        fbuf[pixel_index] = pixelScale(text, lightFix);
      }
    }
#undef PINGO_LERP
  }

  return OK;
};

int object_init(Object *this, Mesh *mesh, Material *material) {
  IF_NULL_RETURN(this, INIT_ERROR);
  IF_NULL_RETURN(mesh, INIT_ERROR);
  // IF_NULL_RETURN(material, INIT_ERROR);

  this->material = material;
  this->mesh = mesh;
  this->counted_mesh = 0;
  this->vertex_count = 0;
  this->renderable.render = &object_render;

  return OK;
}
