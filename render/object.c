#include "object.h"
#include "backend.h"
#include "depth.h"
#include "math/fun.h"
#include "math/mat4.h"
#include "mesh.h"
#include "render/material.h"
#include "renderer.h"
#include "state.h"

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

int object_render(void *this, Mat4 m, Renderer *r) {
  Object *o = this;

  IF_NULL_RETURN(o, RENDER_ERROR);
  IF_NULL_RETURN(r, RENDER_ERROR);

  const Vec2i scrSize = r->framebuffer.size;

  // VIEW MATRIX
  Mat4 v = mat4Inverse(&r->camera_view);
  Mat4 p = r->camera_projection;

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

  for (int i = 0; i < o->mesh->indexes_count; i += 3) {
    const Vec3f *ver1 = &o->mesh->positions[o->mesh->pos_indices[i + 0]];
    const Vec3f *ver2 = &o->mesh->positions[o->mesh->pos_indices[i + 1]];
    const Vec3f *ver3 = &o->mesh->positions[o->mesh->pos_indices[i + 2]];

    Vec2f tca = {0, 0};
    Vec2f tcb = {0, 0};
    Vec2f tcc = {0, 0};

    // A mesh need not carry texture coordinates - teapot and pingo do not.
    // Checking only the material dereferenced NULL for those, so every such
    // mesh crashed the renderer instead of drawing untextured.
    if (o->material != 0 && o->mesh->textCoord != 0 &&
        o->mesh->tex_indices != 0) {
      tca = o->mesh->textCoord[o->mesh->tex_indices[i + 0]];
      tcb = o->mesh->textCoord[o->mesh->tex_indices[i + 1]];
      tcc = o->mesh->textCoord[o->mesh->tex_indices[i + 2]];
    }

    Vec4f a = {ver1->x, ver1->y, ver1->z, 1};
    Vec4f b = {ver2->x, ver2->y, ver2->z, 1};
    Vec4f c = {ver3->x, ver3->y, ver3->z, 1};

    Mat4 vm = mat4MultiplyM(&v, &m);

    a = mat4MultiplyVec4(&a, &vm);
    b = mat4MultiplyVec4(&b, &vm);
    c = mat4MultiplyVec4(&c, &vm);

    // Calc Face Normal
    // Built member-wise on purpose: casting &a from Vec4f* to Vec3f* and
    // dereferencing it violates strict aliasing, which -O2 and above are
    // entitled to act on.
    Vec3f a3 = {a.x, a.y, a.z};
    Vec3f b3 = {b.x, b.y, b.z};
    Vec3f c3 = {c.x, c.y, c.z};
    Vec3f na = vec3fsubV(a3, b3);
    Vec3f nb = vec3fsubV(a3, c3);
    Vec3f normal = vec3Normalize(vec3Cross(na, nb));
    Vec3f light = vec3Normalize((Vec3f){-8, 5, 5});
    float diffuseLight = (1.0 + vec3Dot(normal, light)) * 0.5;
    diffuseLight = MIN(1.0, MAX(diffuseLight, 0));

    a = mat4MultiplyVec4(&a, &p);
    b = mat4MultiplyVec4(&b, &p);
    c = mat4MultiplyVec4(&c, &p);

    // Frustum culling (configurable)
    if (r->enable_frustum_culling && frustum_cull_triangle(a, b, c))
      continue;

    // Triangle is completely behind camera
    if (a.z > 0 && b.z > 0 && c.z > 0)
      continue;

    // Clip-space w, kept because the perspective divide just below replaces
    // it with 1 and the texture interpolation needs it.
    const float aw = a.w;
    const float bw = b.w;
    const float cw = c.w;

    // convert to device coordinates by perspective division
    a.x /= a.w;
    a.y /= a.w;
    a.z /= a.w;
    a.w = 1;
    b.x /= b.w;
    b.y /= b.w;
    b.z /= b.w;
    b.w = 1;
    c.x /= c.w;
    c.y /= c.w;
    c.z /= c.w;
    c.w = 1;

    // Backface culling (configurable)
    if (r->enable_backface_culling) {
      float clocking = isClockWise(a.x, a.y, b.x, b.y, c.x, c.y);
      if (clocking >= 0)
        continue;
    }

    // Compute Screen coordinates (optimized)
    float halfX = scrSize.x * 0.5f;
    float halfY = scrSize.y * 0.5f;
    Vec2i a_s = {(int)(a.x * halfX + halfX), (int)(a.y * halfY + halfY)};
    Vec2i b_s = {(int)(b.x * halfX + halfX), (int)(b.y * halfY + halfY)};
    Vec2i c_s = {(int)(c.x * halfX + halfX), (int)(c.y * halfY + halfY)};

    int32_t minX = MIN(MIN(a_s.x, b_s.x), c_s.x);
    int32_t minY = MIN(MIN(a_s.y, b_s.y), c_s.y);
    int32_t maxX = MAX(MAX(a_s.x, b_s.x), c_s.x);
    int32_t maxY = MAX(MAX(a_s.y, b_s.y), c_s.y);

    minX = MIN(MAX(minX, 0), r->framebuffer.size.x);
    minY = MIN(MAX(minY, 0), r->framebuffer.size.y);
    maxX = MIN(MAX(maxX, 0), r->framebuffer.size.x);
    maxY = MIN(MAX(maxY, 0), r->framebuffer.size.y);

    // Barycentric coordinates at minX/minY corner
    Vec2i minTriangle = {minX, minY};

    int32_t area = orient2d(a_s, b_s, c_s);
    if (area == 0)
      continue;
    float areaInverse = 1.0 / area;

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
    // screen space and divides at the end. The previous code divided by NDC z
    // instead, which is not proportional to w, so texture coordinates barely
    // varied across a surface receding from the camera.
    // 1/w is also the depth value, so it is needed with no material too.
    if (aw == 0 || bw == 0 || cw == 0)
      continue;
    const float invAw = 1.0f / aw;
    const float invBw = 1.0f / bw;
    const float invCw = 1.0f / cw;
    if (o->material != 0) {
      tca.x *= invAw;
      tca.y *= invAw;
      tcb.x *= invBw;
      tcb.y *= invBw;
      tcc.x *= invCw;
      tcc.y *= invCw;
    }

    for (int16_t y = minY; y < maxY;
         y++, w0_row += B12, w1_row += B20, w2_row += B01) {
      int32_t w0 = w0_row;
      int32_t w1 = w1_row;
      int32_t w2 = w2_row;

      for (int32_t x = minX; x < maxX; x++, w0 += A12, w1 += A20, w2 += A01) {
        // Early rejection using bitwise OR (optimization)
        if ((w0 | w1 | w2) < 0)
          continue;

        // Clip against the near and far planes with NDC z.
        const float ndcZ = -(w0 * a.z + w1 * b.z + w2 * c.z) * areaInverse;
        if (ndcZ < -1.0f || ndcZ > 1.0f)
          continue;

        // Interpolated 1/w (the weights sum to area), scaled to [0, 1].
        const float interpInvW = w0 * invAw + w1 * invBw + w2 * invCw;
        float depth = interpInvW * areaInverse * depthScale;
        depth = MIN(1.0f, MAX(depth, 0.0f));

        // Early Z-test (configurable optimization)
        int pixel_index = x + y * scrSize.x;
        if (r->enable_early_z_test) {
          if (depth_check(r->backend->getZetaBuffer(r, r->backend), pixel_index,
                          depth))
            continue;
        } else {
          if (depth_check(r->backend->getZetaBuffer(r, r->backend), pixel_index,
                          depth))
            continue;
        }

        depth_write(r->backend->getZetaBuffer(r, r->backend), pixel_index,
                    depth);

        if (o->material != 0) {
          // Texture lookup

          if (interpInvW == 0) {
            continue;
          }
          const float textCoordx =
              (w0 * tca.x + w1 * tcb.x + w2 * tcc.x) / interpInvW;
          const float textCoordy =
              (w0 * tca.y + w1 * tcb.y + w2 * tcc.y) / interpInvW;

          Pixel text = texture_readF(o->material->texture,
                                     (Vec2f){textCoordx, textCoordy});
          texture_draw(&r->framebuffer, (Vec2i){x, y},
                       pixelMul(text, diffuseLight));
        } else {
          texture_draw(&r->framebuffer, (Vec2i){x, y},
                       pixelMul(pixelFromUInt8(255), diffuseLight));
        }
      }
    }
  }

  return OK;
};

int object_init(Object *this, Mesh *mesh, Material *material) {
  IF_NULL_RETURN(this, INIT_ERROR);
  IF_NULL_RETURN(mesh, INIT_ERROR);
  // IF_NULL_RETURN(material, INIT_ERROR);

  this->material = material;
  this->mesh = mesh;
  this->renderable.render = &object_render;

  return OK;
}
