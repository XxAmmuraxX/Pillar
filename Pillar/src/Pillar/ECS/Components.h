#pragma once

/**
 * @file Components.h
 * @brief Umbrella header that includes all ECS components
 * 
 * Include this single header to access all Pillar ECS components:
 * - Core: Transform, Tag, UUID, Hierarchy
 * - Physics: Rigidbody, Collider, Joint, Velocity
 * - Rendering: Sprite, Mesh, Camera, Animation, Lighting
 * - Gameplay: Bullet, XPGem, Particles
 * - Audio: AudioSource, AudioListener
 */

// Core components
#include "Pillar/ECS/Components/Core/TransformComponent.h"
#include "Pillar/ECS/Components/Core/WorldTransformComponent.h"
#include "Pillar/ECS/Components/Core/TagComponent.h"
#include "Pillar/ECS/Components/Core/UUIDComponent.h"
#include "Pillar/ECS/Components/Core/HierarchyComponent.h"

// Physics components
#include "Pillar/ECS/Components/Physics/RigidbodyComponent.h"
#include "Pillar/ECS/Components/Physics/ColliderComponent.h"
#include "Pillar/ECS/Components/Physics/VelocityComponent.h"
#include "Pillar/ECS/Components/Physics/Rigidbody3DComponent.h"
#include "Pillar/ECS/Components/Physics/CharacterComponent.h"
#include "Pillar/ECS/Components/Physics/Collider3DComponent.h"
#include "Pillar/ECS/Components/Physics/JointComponent.h"

// Rendering components
#include "Pillar/ECS/Components/Rendering/SpriteComponent.h"
#include "Pillar/ECS/Components/Rendering/CameraComponent.h"
#include "Pillar/ECS/Components/Rendering/MeshRendererComponent.h"
#include "Pillar/ECS/Components/Rendering/MeshBonesComponent.h"
#include "Pillar/ECS/Components/Rendering/DirectionalLightComponent.h"
#include "Pillar/ECS/Components/Rendering/FogComponent.h"
#include "Pillar/ECS/Components/Rendering/LampComponent.h"
#include "Pillar/ECS/Components/Rendering/SkyComponent.h"
#include "Pillar/ECS/Components/Rendering/WetnessComponent.h"
#include "Pillar/ECS/Components/Rendering/AnimationComponent.h"
#include "Pillar/ECS/Components/Rendering/AnimationClip.h"
#include "Pillar/ECS/Components/Rendering/AnimationClipBuilder.h"
#include "Pillar/ECS/Components/Rendering/AnimationFrame.h"
#include "Pillar/ECS/Components/Rendering/Light2DComponent.h"
#include "Pillar/ECS/Components/Rendering/ShadowCaster2DComponent.h"

// Gameplay components
#include "Pillar/ECS/Components/Gameplay/BulletComponent.h"
#include "Pillar/ECS/Components/Gameplay/HealthComponent.h"
#include "Pillar/ECS/Components/Gameplay/XPGemComponent.h"
#include "Pillar/ECS/Components/Gameplay/ParticleComponent.h"
#include "Pillar/ECS/Components/Gameplay/ParticleEmitterComponent.h"
#include "Pillar/ECS/Components/Gameplay/ParticleAnimationCurves.h"

// Bones and motions
#include "Pillar/ECS/Components/Motion/AnimatorComponent.h"
#include "Pillar/ECS/Components/Motion/FeetComponent.h"

// Creatures
#include "Pillar/ECS/Components/Creatures/BodyPartComponents.h"
#include "Pillar/ECS/Components/Creatures/CreatureComponent.h"
#include "Pillar/ECS/Components/Creatures/PersonComponent.h"

// Audio components
#include "Pillar/ECS/Components/Audio/AudioSourceComponent.h"
#include "Pillar/ECS/Components/Audio/AudioListenerComponent.h"
