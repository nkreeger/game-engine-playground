#pragma once

#include "engine/mesh.h"

namespace game {

// Every model stands on the ground at the origin and faces +x. Legs are separate,
// so that they can swing: their origin is at the hip or shoulder.

engine::Mesh make_dog();
engine::Mesh make_dog_front_leg();
engine::Mesh make_dog_hind_leg();
engine::Mesh make_rabbit();
engine::Mesh make_squirrel();
engine::Mesh make_critter_leg(engine::Vec3 color);
engine::Mesh make_bread_bag();
engine::Mesh make_wrapping_paper();
engine::Mesh make_sparkle();
// A cross-eyed one, one doing a handstand, and one of Spec.
engine::Mesh make_snowman(int variant);

// `variant` changes the shape: any number will do.
engine::Mesh make_tree(int variant);
// The same tree with a fraction of the triangles, for a forest in the distance.
engine::Mesh make_far_tree(int variant);
engine::Mesh make_bush(int variant);

}  // namespace game
