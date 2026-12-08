#pragma once

#include "fwd.h"
#include "renderable.h"

typedef struct Object {
  Renderable renderable;
  Mesh *mesh;
  Material *material;
  // Set by object_render(): the number of vertices of counted_mesh.
  const Mesh *counted_mesh;
  int vertex_count;
} Object;

extern int object_init(Object *this, Mesh *mesh, Material *material);
