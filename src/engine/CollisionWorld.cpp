// Jolt requires this header before every other Jolt include.
// clang-format off
#include <Jolt/Jolt.h>
// clang-format on

#include "engine/CollisionWorld.hpp"
#include "cgltf.h"
#include "engine/ProjectDocument.hpp"
#include "engine/SceneComponents.hpp"
#include "engine/SceneDocument.hpp"
#include "engine/SceneGraph.hpp"
#include "raymath.h"
#include <Jolt/Core/Factory.h>
#include <Jolt/Core/JobSystemSingleThreaded.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Body/BodyLock.h>
#include <Jolt/Physics/Body/BodyFilter.h>
#include <Jolt/Physics/Collision/CollideShape.h>
#include <Jolt/Physics/Character/CharacterVirtual.h>
#include <Jolt/Physics/Collision/CastResult.h>
#include <Jolt/Physics/Collision/CollisionCollectorImpl.h>
#include <Jolt/Physics/Collision/CollisionDispatch.h>
#include <Jolt/Physics/Collision/RayCast.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/Collision/Shape/ConvexHullShape.h>
#include <Jolt/Physics/Collision/Shape/MeshShape.h>
#include <Jolt/Physics/Collision/Shape/RotatedTranslatedShape.h>
#include <Jolt/Physics/Collision/Shape/SphereShape.h>
#include <Jolt/Physics/Collision/ShapeCast.h>
#include <Jolt/Physics/PhysicsSystem.h>
#include <Jolt/RegisterTypes.h>
#include <algorithm>
#include <cmath>
#include <fstream>
#include <map>
#include <set>
#include <stdexcept>
namespace engine {
namespace {
JPH::Vec3 jv(Vector3 p) { return {p.x, p.y, p.z}; }
Vector3 rv(JPH::Vec3Arg p) { return {p.GetX(), p.GetY(), p.GetZ()}; }
void check(bool ok, const char *message) {
    if (!ok)
        throw std::runtime_error(message);
}
void initJolt() {
    struct Runtime {
        Runtime() {
            JPH::RegisterDefaultAllocator();
            JPH::Factory::sInstance = new JPH::Factory;
            JPH::RegisterTypes();
        }
        ~Runtime() {
            JPH::UnregisterTypes();
            delete JPH::Factory::sInstance;
            JPH::Factory::sInstance = nullptr;
        }
    };
    static Runtime runtime;
}
class BroadPhase final : public JPH::BroadPhaseLayerInterface {
    unsigned int GetNumBroadPhaseLayers() const override { return 1; }
    JPH::BroadPhaseLayer GetBroadPhaseLayer(JPH::ObjectLayer) const override {
        return JPH::BroadPhaseLayer(0);
    }
#if defined(JPH_EXTERNAL_PROFILE) || defined(JPH_PROFILE_ENABLED)
    const char *GetBroadPhaseLayerName(JPH::BroadPhaseLayer) const override { return "Static"; }
#endif
};
class ObjectBroad final : public JPH::ObjectVsBroadPhaseLayerFilter {
    bool ShouldCollide(JPH::ObjectLayer, JPH::BroadPhaseLayer) const override { return true; }
};
JPH::ObjectLayer encoded(CollisionFilter f) { return JPH::ObjectLayer(f.layer | (f.mask << 3)); }
CollisionFilter decoded(JPH::ObjectLayer layer) { return {int(layer & 7), int((layer >> 3) & 255)}; }
constexpr CollisionFilter playerFilter{playerCollisionLayer, 255};
class ObjectPair final : public JPH::ObjectLayerPairFilter {
    bool ShouldCollide(JPH::ObjectLayer a, JPH::ObjectLayer b) const override {
        return filtersInteract(decoded(a), decoded(b));
    }
};
class LayerFilter final : public JPH::ObjectLayerFilter {
    CollisionFilter filter_;

  public:
    explicit LayerFilter(CollisionFilter filter = playerFilter) : filter_(filter) {}
    bool ShouldCollide(JPH::ObjectLayer layer) const override {
        return filtersInteract(filter_, decoded(layer));
    }
};
class SolidFilter final : public JPH::BodyFilter {
    bool ShouldCollideLocked(const JPH::Body &body) const override {
        return !body.IsSensor() && body.GetUserData() != 0;
    }
};
class SensorFilter final : public JPH::BodyFilter {
    bool ShouldCollideLocked(const JPH::Body &body) const override {
        return body.IsSensor() && body.GetUserData() != 0;
    }
};
class UniqueBodies final : public JPH::CollideShapeCollector {
  public:
    std::set<JPH::BodyID> bodies;
    void AddHit(const JPH::CollideShapeResult &hit) override {
        if (hit.mPenetrationDepth >= -.00001f)
            bodies.insert(hit.mBodyID2);
    }
};
JPH::RefConst<JPH::Shape> shapeResult(const JPH::Shape::ShapeResult &result) {
    if (result.HasError())
        throw std::runtime_error(std::string("Forma de colisao invalida: ") + result.GetError().c_str());
    return result.Get();
}
JPH::RefConst<JPH::Shape> capsule(float radius, float height) {
    JPH::CapsuleShapeSettings c(height * .5f - radius, radius);
    const auto base = shapeResult(c.Create());
    return shapeResult(
        JPH::RotatedTranslatedShapeSettings({0, height * .5f, 0}, JPH::Quat::sIdentity(), base).Create());
}
// Same node world transforms and primitive triangles used by raylib's static
// GLB loader.
std::vector<CollisionTriangle> meshTriangles(const std::filesystem::path &file) {
    validateStaticGlb(file);
    std::ifstream input(file, std::ios::binary);
    std::vector<unsigned char> bytes(std::filesystem::file_size(file));
    input.read(reinterpret_cast<char *>(bytes.data()), bytes.size());
    check(bool(input), "Falha ao ler malha de colisao.");
    cgltf_options options{};
    cgltf_data *raw = nullptr;
    check(cgltf_parse(&options, bytes.data(), bytes.size(), &raw) == cgltf_result_success,
          "GLB de colisao invalido.");
    std::unique_ptr<cgltf_data, decltype(&cgltf_free)> data(raw, cgltf_free);
    check(cgltf_load_buffers(&options, data.get(), file.u8string().c_str()) == cgltf_result_success &&
              cgltf_validate(data.get()) == cgltf_result_success,
          "Buffers de colisao invalidos.");
    std::vector<CollisionTriangle> triangles;
    for (std::size_t n = 0; n < data->nodes_count; ++n) {
        const auto &node = data->nodes[n];
        if (!node.mesh)
            continue;
        float m[16];
        cgltf_node_transform_world(&node, m);
        for (std::size_t p = 0; p < node.mesh->primitives_count; ++p) {
            const auto &part = node.mesh->primitives[p];
            check(part.type == cgltf_primitive_type_triangles, "Colisao por malha exige triangulos.");
            const cgltf_accessor *positions = nullptr;
            for (std::size_t a = 0; a < part.attributes_count; ++a)
                if (part.attributes[a].type == cgltf_attribute_type_position)
                    positions = part.attributes[a].data;
            check(positions && positions->type == cgltf_type_vec3, "Malha de colisao sem posicoes.");
            const auto count = part.indices ? part.indices->count : positions->count;
            check(count % 3 == 0 && count / 3 <= 250000 && triangles.size() + count / 3 <= 250000,
                  "Malha de colisao excede 250 mil triangulos por recurso.");
            const auto vertex = [&](std::size_t i) {
                const auto index = part.indices ? cgltf_accessor_read_index(part.indices, i) : i;
                float v[3];
                check(index < positions->count && cgltf_accessor_read_float(positions, index, v, 3),
                      "Indice de colisao invalido.");
                Vector3 result{m[0] * v[0] + m[4] * v[1] + m[8] * v[2] + m[12],
                               m[1] * v[0] + m[5] * v[1] + m[9] * v[2] + m[13],
                               m[2] * v[0] + m[6] * v[1] + m[10] * v[2] + m[14]};
                check(std::isfinite(Vector3Length(result)), "Vertice de colisao nao finito.");
                return result;
            };
            for (std::size_t i = 0; i < count; i += 3)
                triangles.push_back({vertex(i), vertex(i + 1), vertex(i + 2)});
        }
    }
    check(!triangles.empty(), "Malha de colisao vazia.");
    return triangles;
}
} // namespace
struct CollisionWorld::Impl {
    struct Entry {
        JPH::BodyID id;
        std::string object;
        bool dynamic = false, sensor = false, removed = false;
        Matrix initialWorld{};
        Vector3 center{};
    };
    struct Simulation {
        JPH::TempAllocatorImpl allocator{32 * 1024 * 1024};
        JPH::JobSystemSingleThreaded jobs{1024};
        double accumulator = 0, time = 0;
        JPH::RefConst<JPH::Shape> playerShape;
        float playerRadius = 0, playerHeight = 0;
    };
    BroadPhase broad;
    ObjectBroad objectBroad;
    ObjectPair pair;
    JPH::PhysicsSystem system;
    std::vector<Entry> entries;
    std::size_t triangles = 0;
    std::unique_ptr<Simulation> simulation;
    std::vector<TriggerEvent> events;
    std::vector<TriggerEvent> changes;
    std::vector<TriggerOverlap> overlaps;
    std::set<std::pair<std::string, std::string>> previous;
    explicit Impl(bool simulate) {
        system.Init(4097, 0, 16384, 16384, broad, objectBroad, pair);
        system.SetGravity({0, -9.80665f, 0});
        auto settings = system.GetPhysicsSettings();
        settings.mPenetrationSlop = .002f;
        system.SetPhysicsSettings(settings);
        if (simulate)
            simulation = std::make_unique<Simulation>();
    }
    ~Impl() {
        auto &api = system.GetBodyInterface();
        for (const auto &e : entries) {
            if (!e.removed) api.RemoveBody(e.id);
            api.DestroyBody(e.id);
        }
    }
    const Entry *find(JPH::BodyID id) const {
        JPH::BodyLockRead lock(system.GetBodyLockInterface(), id);
        if (!lock.Succeeded())
            return nullptr;
        const auto index = lock.GetBody().GetUserData();
        return index > 0 && index <= entries.size() ? &entries[index - 1] : nullptr;
    }
    void add(JPH::RefConst<JPH::Shape> shape, Vector3 position, const SceneObject *o, Matrix world) {
        check(entries.size() < 4096, "Limite de 4096 corpos de colisao por cena.");
        const bool dynamic = simulation && o && o->rigidBody && o->rigidBody->enabled;
        const bool sensor = o && o->boxCollider.sensor;
        JPH::BodyCreationSettings settings(shape, jv(position), JPH::Quat::sIdentity(),
                                           dynamic ? JPH::EMotionType::Dynamic : JPH::EMotionType::Static,
                                           encoded(o ? o->boxCollider.filter : CollisionFilter{}));
        settings.mUserData = entries.size() + 1;
        settings.mIsSensor = sensor;
        if (o && o->rigidBody) {
            const auto &r = *o->rigidBody;
            settings.mFriction = r.friction;
            settings.mRestitution = r.restitution;
            if (dynamic) {
                settings.mOverrideMassProperties = JPH::EOverrideMassProperties::CalculateInertia;
                settings.mMassPropertiesOverride.mMass = r.mass;
                settings.mGravityFactor = r.gravityScale;
                settings.mLinearDamping = r.linearDamping;
                settings.mAngularDamping = r.angularDamping;
                settings.mLinearVelocity = jv(r.velocity);
                settings.mMotionQuality = JPH::EMotionQuality::LinearCast;
                settings.mMaxLinearVelocity = 100;
                if (r.lockRotation)
                    settings.mAllowedDOFs = JPH::EAllowedDOFs::TranslationX |
                                            JPH::EAllowedDOFs::TranslationY | JPH::EAllowedDOFs::TranslationZ;
            }
        }
        auto *body = system.GetBodyInterface().CreateBody(settings);
        check(body, "Falha ao criar corpo fisico.");
        entries.push_back({body->GetID(), o ? o->id : "", dynamic, sensor, false, world, position});
        system.GetBodyInterface().AddBody(body->GetID(), dynamic ? JPH::EActivation::Activate
                                                                 : JPH::EActivation::DontActivate);
    }
};
CollisionWorld::CollisionWorld(bool simulation) {
    initJolt();
    impl_ = std::make_unique<Impl>(simulation);
}
CollisionWorld::~CollisionWorld() = default;
std::size_t CollisionWorld::bodyCount() const { return std::count_if(impl_->entries.begin(),impl_->entries.end(),[](const auto &e){return !e.removed;}); }
std::size_t CollisionWorld::triangleCount() const { return impl_->triangles; }
void CollisionWorld::addBox(BoundingBox local, Matrix world, bool oriented, const SceneObject *definition) {
    const auto bounds = matrixBounds(world, local);
    const auto center = Vector3Scale(Vector3Add(bounds.min, bounds.max), .5f);
    if (!oriented) {
        const auto half = Vector3Scale(Vector3Subtract(bounds.max, bounds.min), .5f);
        check(half.x > 0 && half.y > 0 && half.z > 0, "Caixa de colisao sem volume.");
        impl_->add(shapeResult(JPH::BoxShapeSettings(
                                   jv(half), std::min({.01f, half.x * .1f, half.y * .1f, half.z * .1f}))
                                   .Create()),
                   center, definition, world);
    } else {
        JPH::Array<JPH::Vec3> points;
        for (int i = 0; i < 8; ++i)
            points.push_back(jv(Vector3Subtract(
                Vector3Transform({i & 1 ? local.max.x : local.min.x, i & 2 ? local.max.y : local.min.y,
                                  i & 4 ? local.max.z : local.min.z},
                                 world),
                center)));
        // Hull preserves a sheared parent transform too; no enlarged world AABB.
        JPH::ConvexHullShapeSettings shape(points, 0);
        impl_->add(shapeResult(shape.Create()), center, definition, world);
    }
}
void CollisionWorld::addMesh(const std::vector<CollisionTriangle> &triangles, const SceneObject *definition) {
    check(!triangles.empty() && triangles.size() <= 1000000 - impl_->triangles,
          "Limite de um milhao de triangulos de colisao por cena.");
    Vector3 center = triangles[0].a;
    JPH::TriangleList list;
    list.reserve(triangles.size());
    for (const auto &t : triangles) {
        const auto a = Vector3Subtract(t.a, center), b = Vector3Subtract(t.b, center),
                   c = Vector3Subtract(t.c, center);
        check(std::isfinite(Vector3Length(a)) && std::isfinite(Vector3Length(b)) &&
                  std::isfinite(Vector3Length(c)),
              "Triangulo nao finito.");
        if (Vector3LengthSqr(Vector3CrossProduct(Vector3Subtract(b, a), Vector3Subtract(c, a))) > 1e-12f)
            list.emplace_back(jv(a), jv(b), jv(c));
    }
    check(!list.empty(), "Malha de colisao sem triangulos com area.");
    const auto count = list.size();
    JPH::MeshShapeSettings shape(list);
    impl_->add(shapeResult(shape.Create()), center, definition, MatrixIdentity());
    impl_->triangles += count;
}
std::string CollisionWorld::groundObject(Vector3 feet) const {
    JPH::RRayCast cast(jv(Vector3Add(feet,{0,.25f,0})),jv({0,-.6f,0}));
    JPH::RayCastSettings settings;
    settings.mBackFaceModeTriangles=JPH::EBackFaceMode::CollideWithBackFaces;
    JPH::ClosestHitCollisionCollector<JPH::CastRayCollector> collector;
    impl_->system.GetNarrowPhaseQuery().CastRay(cast,settings,collector,{},LayerFilter{},SolidFilter{});
    if(collector.HadHit())for(const auto &e:impl_->entries)if(e.id==collector.mHit.mBodyID)return e.object;
    return {};
}
void CollisionWorld::finish() { impl_->system.OptimizeBroadPhase(); }
RayCollision CollisionWorld::raycast(Ray ray, float distance, float radius) const {
    RayCollision hit{};
    hit.distance = INFINITY;
    if (!std::isfinite(distance) || !std::isfinite(radius) || !std::isfinite(Vector3Length(ray.position)) ||
        !std::isfinite(Vector3Length(ray.direction)) || distance <= 0 ||
        Vector3LengthSqr(ray.direction) < 1e-10f)
        return hit;
    const auto direction = Vector3Normalize(ray.direction);
    const auto delta = jv(Vector3Scale(direction, distance));
    if (radius > 0) {
        JPH::SphereShape sphere(radius);
        JPH::RShapeCast cast(&sphere, JPH::Vec3::sOne(), JPH::RMat44::sTranslation(jv(ray.position)), delta);
        JPH::ShapeCastSettings settings;
        settings.mBackFaceModeTriangles = JPH::EBackFaceMode::CollideWithBackFaces;
        JPH::ClosestHitCollisionCollector<JPH::CastShapeCollector> collector;
        impl_->system.GetNarrowPhaseQuery().CastShape(cast, settings, JPH::RVec3::sZero(), collector, {},
                                                      LayerFilter{}, SolidFilter{});
        if (collector.HadHit()) {
            hit.hit = true;
            hit.distance = collector.mHit.mFraction * distance;
            hit.point = Vector3Add(ray.position, Vector3Scale(direction, hit.distance));
            hit.normal = rv(-collector.mHit.mPenetrationAxis.NormalizedOr(JPH::Vec3::sAxisY()));
        }
    } else {
        JPH::RRayCast cast(jv(ray.position), delta);
        JPH::RayCastSettings settings;
        settings.mBackFaceModeTriangles = JPH::EBackFaceMode::CollideWithBackFaces;
        JPH::ClosestHitCollisionCollector<JPH::CastRayCollector> collector;
        impl_->system.GetNarrowPhaseQuery().CastRay(cast, settings, collector, {}, LayerFilter{},
                                                    SolidFilter{});
        if (collector.HadHit()) {
            hit.hit = true;
            hit.distance = collector.mHit.mFraction * distance;
            hit.point = Vector3Add(ray.position, Vector3Scale(direction, hit.distance));
            JPH::BodyLockRead lock(impl_->system.GetBodyLockInterface(), collector.mHit.mBodyID);
            if (lock.Succeeded())
                hit.normal =
                    rv(lock.GetBody().GetWorldSpaceSurfaceNormal(collector.mHit.mSubShapeID2, jv(hit.point)));
            if (Vector3DotProduct(hit.normal, direction) > 0)
                hit.normal = Vector3Negate(hit.normal);
        }
    }
    return hit;
}
RayCollision CollisionWorld::sweepBox(BoundingBox bounds, Vector3 displacement) const {
    RayCollision hit{};
    hit.distance = INFINITY;
    const auto half = Vector3Scale(Vector3Subtract(bounds.max, bounds.min), .5f);
    const auto center = Vector3Scale(Vector3Add(bounds.max, bounds.min), .5f);
    if (half.x <= 0 || half.y <= 0 || half.z <= 0 || Vector3LengthSqr(displacement) < 1e-10f)
        return hit;
    JPH::BoxShape shape(jv(half), 0);
    JPH::RShapeCast cast(&shape, JPH::Vec3::sOne(), JPH::RMat44::sTranslation(jv(center)), jv(displacement));
    JPH::ShapeCastSettings settings;
    settings.mBackFaceModeTriangles = JPH::EBackFaceMode::CollideWithBackFaces;
    // Authoring support considers every solid surface, independent of player masks.
    JPH::ClosestHitCollisionCollector<JPH::CastShapeCollector> collector;
    impl_->system.GetNarrowPhaseQuery().CastShape(cast, settings, JPH::RVec3::sZero(), collector, {}, {},
                                                  SolidFilter{});
    if (collector.HadHit()) {
        hit.hit = true;
        hit.distance = std::max(0.f, collector.mHit.mFraction) * Vector3Length(displacement);
        hit.point = rv(collector.mHit.mContactPointOn2);
        hit.normal = rv(-collector.mHit.mPenetrationAxis.NormalizedOr(JPH::Vec3::sAxisY()));
    }
    return hit;
}
std::size_t CollisionWorld::dynamicCount() const {
    return std::count_if(impl_->entries.begin(), impl_->entries.end(),
                         [](const auto &e) { return !e.removed && e.dynamic; });
}
std::size_t CollisionWorld::activeCount() const {
    std::size_t result = 0;
    const auto &api = impl_->system.GetBodyInterface();
    for (const auto &e : impl_->entries)
        if (!e.removed && e.dynamic && api.IsActive(e.id))
            ++result;
    return result;
}
const std::vector<TriggerEvent> &CollisionWorld::events() const { return impl_->events; }
const std::vector<TriggerEvent> &CollisionWorld::triggerChanges() const { return impl_->changes; }
const std::vector<TriggerOverlap> &CollisionWorld::overlaps() const { return impl_->overlaps; }
void CollisionWorld::restoreBodies(const std::map<std::string,PhysicsBodyState> &states) {
    check(bool(impl_->simulation),"Snapshot de edicao nao restaura corpos.");
    check(states.size()==dynamicCount(),"Quantidade de corpos salvos difere da cena.");
    for(const auto &entry:states){
        const auto found=std::find_if(impl_->entries.begin(),impl_->entries.end(),[&](const auto &e){return !e.removed&&e.dynamic&&e.object==entry.first;});
        const auto &s=entry.second;
        const float q=QuaternionLength(s.rotation);
        check(found!=impl_->entries.end() && s.dynamic && !s.sensor && std::isfinite(Vector3Length(s.position)) && Vector3Length(s.position)<2000000 && std::isfinite(Vector3Length(s.velocity)) && Vector3Length(s.velocity)<=500 && std::isfinite(Vector3Length(s.angularVelocity)) && Vector3Length(s.angularVelocity)<=500 && std::isfinite(q)&&std::abs(q-1)<.001f,"Corpo fisico salvo invalido.");
    }
    auto &api=impl_->system.GetBodyInterface();
    for(const auto &e:impl_->entries)if(!e.removed&&e.dynamic){const auto &s=states.at(e.object);
        api.SetPositionAndRotation(e.id,jv(s.position),{s.rotation.x,s.rotation.y,s.rotation.z,s.rotation.w},JPH::EActivation::Activate);
        api.SetLinearAndAngularVelocity(e.id,jv(s.velocity),jv(s.angularVelocity));
        if(s.sleeping)api.DeactivateBody(e.id);
    }
}
void CollisionWorld::removeObjects(const std::vector<std::string> &objects) {
    check(bool(impl_->simulation), "Somente a simulacao pode remover corpos.");
    const std::set<std::string> ids(objects.begin(), objects.end());
    for (auto &e : impl_->entries) if (!e.removed && ids.count(e.object)) {
        impl_->system.GetBodyInterface().RemoveBody(e.id);
        e.removed = true;
    }
    // Keep vector indices/user data stable for the surviving bodies. Removed
    // bodies are destroyed with this world. No synthetic gameplay exit event.
    for (auto it = impl_->previous.begin(); it != impl_->previous.end();)
        if (ids.count(it->first) || ids.count(it->second)) it = impl_->previous.erase(it);
        else ++it;
    impl_->overlaps.erase(std::remove_if(impl_->overlaps.begin(), impl_->overlaps.end(), [&](const auto &p){return ids.count(p.trigger) || ids.count(p.other);}),impl_->overlaps.end());
    impl_->changes.erase(std::remove_if(impl_->changes.begin(), impl_->changes.end(), [&](const auto &p){return ids.count(p.trigger) || ids.count(p.other);}),impl_->changes.end());
}
void CollisionWorld::step(float dt) {
    check(bool(impl_->simulation), "Snapshot de edicao nao pode ser simulado.");
    if (!std::isfinite(dt) || dt <= 0)
        return;
    auto &sim = *impl_->simulation;
    sim.accumulator += std::min(dt, .1f);
    constexpr double h = 1.0 / 120;
    while (sim.accumulator + 1e-9 >= h) {
        const auto error = impl_->system.Update(float(h), 1, &sim.allocator, &sim.jobs);
        check(error == JPH::EPhysicsUpdateError::None,
              "Capacidade de contatos da fisica excedida; reduza os corpos sobrepostos.");
        sim.accumulator = std::max(0.0, sim.accumulator - h);
        sim.time += h;
    }
}
std::optional<PhysicsBodyState> CollisionWorld::bodyState(const std::string &object) const {
    for (const auto &e : impl_->entries)
        if (!e.removed && e.object == object) {
            const auto &api = impl_->system.GetBodyInterface();
            const auto q = api.GetRotation(e.id);
            return PhysicsBodyState{rv(api.GetPosition(e.id)),
                                    rv(api.GetLinearVelocity(e.id)),
                                    rv(api.GetAngularVelocity(e.id)),
                                    {q.GetX(), q.GetY(), q.GetZ(), q.GetW()},
                                    e.dynamic,
                                    e.dynamic && !api.IsActive(e.id),
                                    e.sensor};
        }
    return {};
}
bool CollisionWorld::applyImpulse(const std::string &object, Vector3 impulse) {
    if (!impl_->simulation || !std::isfinite(Vector3Length(impulse)) || Vector3Length(impulse) > 100000)
        return false;
    for (const auto &e : impl_->entries)
        if (!e.removed && e.object == object && e.dynamic) {
            impl_->system.GetBodyInterface().AddImpulse(e.id, jv(impulse));
            return true;
        }
    return false;
}
void CollisionWorld::writeTransforms(SceneDocument &runtime) const {
    const SceneGraph graph(runtime);
    const auto &api = impl_->system.GetBodyInterface();
    for (const auto &e : impl_->entries)
        if (!e.removed && e.dynamic) {
            auto &o = runtime.objects[graph.index(e.object)];
            const auto p = rv(api.GetPosition(e.id));
            const auto q = api.GetRotation(e.id);
            const Quaternion rotation{q.GetX(), q.GetY(), q.GetZ(), q.GetW()};
            const auto world = MatrixMultiply(
                MatrixMultiply(
                    MatrixMultiply(e.initialWorld, MatrixTranslate(-e.center.x, -e.center.y, -e.center.z)),
                    QuaternionToMatrix(rotation)),
                MatrixTranslate(p.x, p.y, p.z));
            const auto local = MatrixMultiply(world, MatrixInvert(graph.parentWorld(o.id)));
            SceneObject pose;
            check(decomposeTransform(local, pose),
                  "Transformacao fisica nao pode ser representada na hierarquia.");
            o.position = pose.position;
            o.rotation = pose.rotation;
            o.scale = pose.scale;
        }
}
void CollisionWorld::updateTriggers(Vector3 feet, float radius, float height) {
    impl_->changes.clear();
    check(bool(impl_->simulation), "Snapshot de edicao nao produz eventos de gatilho.");
    if (std::none_of(impl_->entries.begin(), impl_->entries.end(), [](const auto &e) { return !e.removed && e.sensor; }))
        return;
    std::set<std::pair<std::string, std::string>> current;
    JPH::CollideShapeSettings settings;
    for (const auto &sensor : impl_->entries)
        if (!sensor.removed && sensor.sensor) {
            JPH::RefConst<JPH::Shape> shape;
            JPH::RMat44 transform;
            CollisionFilter filter;
            {
                JPH::BodyLockRead lock(impl_->system.GetBodyLockInterface(), sensor.id);
                if (!lock.Succeeded())
                    continue;
                shape = lock.GetBody().GetShape();
                transform = lock.GetBody().GetCenterOfMassTransform();
                filter = decoded(lock.GetBody().GetObjectLayer());
            }
            UniqueBodies contacts;
            impl_->system.GetNarrowPhaseQuery().CollideShape(shape, JPH::Vec3::sOne(), transform, settings,
                                                             JPH::RVec3::sZero(), contacts, {},
                                                             LayerFilter(filter), SolidFilter{});
            for (const auto id : contacts.bodies)
                if (const auto *other = impl_->find(id); other && !other->object.empty())
                    current.insert({sensor.object, other->object});
        }
    if (radius > 0 && height >= 2 * radius && std::isfinite(Vector3Length(feet))) {
        auto &sim = *impl_->simulation;
        if (!sim.playerShape || sim.playerRadius != radius || sim.playerHeight != height) {
            sim.playerShape = capsule(radius, height);
            sim.playerRadius = radius;
            sim.playerHeight = height;
        }
        const auto shape = sim.playerShape;
        UniqueBodies contacts;
        // Shape COM is height/2 above the feet; this is an exact capsule overlap,
        // not an expanded world box around the player's position.
        impl_->system.GetNarrowPhaseQuery().CollideShape(
            shape, JPH::Vec3::sOne(), JPH::RMat44::sTranslation(jv(Vector3Add(feet, {0, height * .5f, 0}))),
            settings, JPH::RVec3::sZero(), contacts, {}, LayerFilter{}, SensorFilter{});
        for (const auto id : contacts.bodies)
            if (const auto *sensor = impl_->find(id))
                current.insert({sensor->object, "@player"});
    }
    check(current.size() <= 4096, "Limite de 4096 sobreposicoes de gatilho simultaneas.");
    const auto emit = [&](const auto &pair, bool entered) {
        if (impl_->events.size() == 64)
            impl_->events.erase(impl_->events.begin());
        impl_->events.push_back({pair.first, pair.second, entered, impl_->simulation->time});
        impl_->changes.push_back({pair.first, pair.second, entered, impl_->simulation->time});
    };
    for (const auto &pair : current)
        if (!impl_->previous.count(pair))
            emit(pair, true);
    for (const auto &pair : impl_->previous)
        if (!current.count(pair))
            emit(pair, false);
    impl_->previous = std::move(current);
    impl_->overlaps.clear();
    for (const auto &pair : impl_->previous)
        impl_->overlaps.push_back({pair.first, pair.second});
}
struct CapsuleMotor::Impl {
    std::shared_ptr<const CollisionWorld> world;
    JPH::TempAllocatorImpl allocator{4 * 1024 * 1024};
    JPH::RefConst<JPH::Shape> standing, crouching, innerStanding, innerCrouching;
    JPH::Ref<JPH::CharacterVirtual> character;
    bool isCrouched = false;
};
CapsuleMotor::CapsuleMotor(std::shared_ptr<const CollisionWorld> world, Vector3 feet, float radius,
                           float height, float crouchHeight, float slope)
    : impl_(std::make_unique<Impl>()) {
    impl_->world = std::move(world);
    impl_->standing = capsule(radius, height);
    impl_->crouching = capsule(radius, crouchHeight);
    JPH::CharacterVirtualSettings settings;
    settings.mShape = impl_->standing;
    settings.mMaxSlopeAngle = slope * DEG2RAD;
    settings.mSupportingVolume = JPH::Plane(JPH::Vec3::sAxisY(), -radius);
    settings.mEnhancedInternalEdgeRemoval = true;
    settings.mCharacterPadding = .005f;
    settings.mPredictiveContactDistance = .025f;
    if (impl_->world->impl_->simulation) {
        impl_->innerStanding =
            shapeResult(JPH::RotatedTranslatedShapeSettings({0, .02f, 0}, JPH::Quat::sIdentity(),
                                                            capsule(radius - .02f, height - .04f))
                            .Create());
        impl_->innerCrouching =
            shapeResult(JPH::RotatedTranslatedShapeSettings({0, .02f, 0}, JPH::Quat::sIdentity(),
                                                            capsule(radius - .02f, crouchHeight - .04f))
                            .Create());
        settings.mInnerBodyShape = impl_->innerStanding;
        settings.mInnerBodyLayer = encoded(playerFilter);
    }
    impl_->character =
        new JPH::CharacterVirtual(&settings, jv(feet), JPH::Quat::sIdentity(), &impl_->world->impl_->system);
    impl_->character->RefreshContacts({}, LayerFilter{}, SolidFilter{}, {}, impl_->allocator);
}
CapsuleMotor::~CapsuleMotor() = default;
bool CapsuleMotor::belongsTo(const std::shared_ptr<const CollisionWorld> &world) const {
    return impl_->world == world;
}
bool CapsuleMotor::crouch(bool requested) {
    if (requested != impl_->isCrouched &&
        impl_->character->SetShape(requested ? impl_->crouching : impl_->standing, .001f, {}, LayerFilter{},
                                   SolidFilter{}, {}, impl_->allocator)) {
        impl_->isCrouched = requested;
        if (impl_->innerStanding)
            impl_->character->SetInnerBodyShape(requested ? impl_->innerCrouching : impl_->innerStanding);
    }
    return impl_->isCrouched;
}
CapsuleMove CapsuleMotor::move(Vector3 velocity, float dt, float stepHeight, bool stick) {
    auto &c = *impl_->character;
    c.SetLinearVelocity(jv(velocity));
    const auto before = c.GetPosition();
    JPH::CharacterVirtual::ExtendedUpdateSettings settings;
    settings.mWalkStairsStepUp = {0, stick ? stepHeight : 0, 0};
    settings.mStickToFloorStepDown = {0, stick ? -.18f : 0, 0};
    c.ExtendedUpdate(dt, impl_->world->impl_->simulation ? JPH::Vec3(0, -9.80665f, 0) : JPH::Vec3::sZero(),
                     settings, {}, LayerFilter{}, SolidFilter{}, {}, impl_->allocator);
    // A capsule's rounded toe can touch the upper corner before its feet
    // reach the tread. Do not let repeated stair trials ratchet onto a step
    // taller than the authored limit (padding/solver tolerance aside).
    if (stick && c.GetGroundState() == JPH::CharacterBase::EGroundState::OnGround &&
        c.GetGroundPosition().GetY() > before.GetY() + stepHeight + .008f) {
        c.SetPosition(before);
        c.RefreshContacts({}, LayerFilter{}, SolidFilter{}, {}, impl_->allocator);
        c.SetLinearVelocity(jv(velocity));
        settings.mWalkStairsStepUp = JPH::Vec3::sZero();
        c.ExtendedUpdate(dt,
                         impl_->world->impl_->simulation ? JPH::Vec3(0, -9.80665f, 0) : JPH::Vec3::sZero(),
                         settings, {}, LayerFilter{}, SolidFilter{}, {}, impl_->allocator);
    }
    return {rv(c.GetPosition()), rv(c.GetLinearVelocity()),
            c.GetGroundState() == JPH::CharacterBase::EGroundState::OnGround,
            c.GetGroundState() == JPH::CharacterBase::EGroundState::OnSteepGround};
}
namespace {
std::shared_ptr<CollisionWorld> buildWorld(const SceneDocument &document, bool simulation) {
    document.validate();
    const SceneGraph graph(document);
    auto world = std::make_shared<CollisionWorld>(simulation);
    std::map<std::string, std::vector<CollisionTriangle>> meshes;
    for (std::size_t i = 0; i < document.objects.size(); ++i) {
        const auto &o = document.objects[i];
        const auto bounds = localColliderBounds(document, o);
        if (!bounds)
            continue;
        if (o.boxCollider.shape == ColliderShape::StaticMesh) {
            auto it = meshes.find(o.asset);
            if (it == meshes.end())
                it = meshes.emplace(o.asset, meshTriangles(document.asset(o.asset)->file)).first;
            auto triangles = it->second;
            for (auto &t : triangles) {
                t.a = Vector3Transform(t.a, graph.world(i));
                t.b = Vector3Transform(t.b, graph.world(i));
                t.c = Vector3Transform(t.c, graph.world(i));
            }
            world->addMesh(triangles, &o);
        } else
            world->addBox(*bounds, graph.world(i), o.boxCollider.shape == ColliderShape::OrientedBox, &o);
    }
    if(document.terrain) {
        const auto &t=*document.terrain;
        std::vector<CollisionTriangle> triangles;
        triangles.reserve(t.cells*t.cells*2);
        for(int z=0;z<t.cells;++z)for(int x=0;x<t.cells;++x) {
            const auto a=t.vertex(x,z),b=t.vertex(x+1,z),c=t.vertex(x,z+1),d=t.vertex(x+1,z+1);
            triangles.push_back({a,c,b});triangles.push_back({b,c,d});
        }
        world->addMesh(triangles);
    }
    world->finish();
    return world;
}
} // namespace
std::shared_ptr<const CollisionWorld> buildCollisionWorld(const SceneDocument &document) {
    return buildWorld(document, false);
}
std::shared_ptr<CollisionWorld> buildPhysicsWorld(const SceneDocument &document) {
    return buildWorld(document, true);
}
} // namespace engine
