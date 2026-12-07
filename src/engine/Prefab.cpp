#include "engine/Prefab.hpp"
#include "engine/AssetLibrary.hpp"
#include "engine/SceneGraph.hpp"
#include "engine/SceneLighting.hpp"
#include "engine/SceneMaterials.hpp"
#include "engine/TransformComparison.hpp"
#include "raymath.h"
#include <algorithm>
#include <stdexcept>
#include <sstream>
#include <type_traits>
#include <unordered_map>
#include <unordered_set>
namespace engine {
namespace {
using Map = std::unordered_map<std::string, std::string>;
void check(bool ok, const char *message) {
    if (!ok)
        throw std::runtime_error(message);
}
bool near(Vector3 a, Vector3 b) { return Vector3Distance(a, b) < .00001f; }
bool transformEqual(const SceneObject &a, const SceneObject &b) {
    return near(a.position, b.position) && near(a.scale, b.scale) && sameRotation(a.rotation, b.rotation);
}
bool modelEqual(const SceneObject &a, const SceneObject &b) {
    return a.asset == b.asset && a.modelEnabled == b.modelEnabled;
}
bool collisionEqual(const SceneObject &a, const SceneObject &b) {
    if (a.collision != b.collision)
        return false;
    if (!a.collision)
        return true;
    const auto &x = a.boxCollider, &y = b.boxCollider;
    return x.sensor == y.sensor && x.filter.layer == y.filter.layer && x.filter.mask == y.filter.mask &&
           x.surface == y.surface && x.shape == y.shape && x.enabled == y.enabled && x.fitModel == y.fitModel &&
           near(x.center, y.center) && near(x.size, y.size);
}
SceneObject *find(SceneDocument &s, const std::string &id) {
    const auto it =
        std::find_if(s.objects.begin(), s.objects.end(), [&](const auto &o) { return o.id == id; });
    return it == s.objects.end() ? nullptr : &*it;
}
const SceneObject *find(const SceneDocument &s, const std::string &id) {
    const auto it =
        std::find_if(s.objects.begin(), s.objects.end(), [&](const auto &o) { return o.id == id; });
    return it == s.objects.end() ? nullptr : &*it;
}
void editable(const SceneDocument &s, const std::vector<std::string> &ids) {
    const SceneGraph graph(s);
    check(!ids.empty(), "Selecione objetos para criar ou editar um prefab.");
    for (const auto &id : graph.subtree(ids)) {
        const auto i = graph.index(id);
        check(!graph.hidden(i) && !graph.locked(i),
              "Mostre e desbloqueie a subarvore antes de editar o prefab.");
    }
}
void local(SceneObject &o) {
    o.local = true;
    o.transformOverride = true;
    o.assetOverride = true;
    o.collisionOverride = true;
    o.nameOverride = true;
    o.parentOverride = true;
    o.group = o.asset.empty() && !o.collision && !o.pointLight && !o.audioSource && !o.behavior && !o.entryPoint && !o.collectible;
    o.materialOverride = !o.materials.empty();
    o.lightOverride = o.pointLight.has_value();
    o.audioOverride=o.audioSource.has_value();
    o.behaviorOverride=o.behavior.has_value();
    o.entryOverride=o.entryPoint;
    o.collectibleOverride=o.collectible.has_value();
    o.bodyOverride = o.rigidBody.has_value();
}
void source(SceneObject &o) {
    o.local = false;
    o.transformOverride = false;
    o.assetOverride = false;
    o.collisionOverride = false;
    o.nameOverride = false;
    o.parentOverride = false;
    o.materialOverride = false;
    o.lightOverride = false;
    o.audioOverride=false;
    o.behaviorOverride=false;
    o.entryOverride=false;
    o.collectibleOverride=false;
    o.bodyOverride = false;
    o.editorHidden = false;
    o.editorLocked = false;
    o.group = o.asset.empty() && !o.collision && !o.pointLight && !o.audioSource && !o.behavior && !o.entryPoint && !o.collectible;
}
std::string sourceRoot(const SceneDocument &prefab) {
    check(!prefab.prefabId.empty() && prefab.prefabs.empty(), "Recurso nao e um prefab compativel.");
    std::string root;
    for (const auto &o : prefab.objects)
        if (o.parent.empty()) {
            check(root.empty(), "Prefab deve ter uma raiz.");
            root = o.id;
        }
    check(!root.empty(), "Prefab sem raiz.");
    return root;
}
SceneDocument mergeAssets(SceneDocument &scene, SceneDocument prefab) {
    Map replacements;
    for (auto a : prefab.assets) {
        if (const auto *existing = scene.asset(a.id)) {
            if (!near(existing->bounds.min, a.bounds.min) || !near(existing->bounds.max, a.bounds.max) ||
                (existing->file != a.file && modelFileHash(existing->file) != modelFileHash(a.file))) {
                const auto previous = a.id;
                const auto hash = modelFileHash(a.file);
                std::string reused;
                // An earlier update may already have resolved this source-ID
                // collision. Reuse its contents instead of allocating again.
                for (const auto &candidate : scene.assets)
                    if (near(candidate.bounds.min, a.bounds.min) &&
                        near(candidate.bounds.max, a.bounds.max) &&
                        (candidate.file == a.file || modelFileHash(candidate.file) == hash)) {
                        reused = candidate.id;
                        break;
                    }
                if (reused.empty()) {
                    a.id = newSceneId();
                    scene.assets.push_back(a);
                } else
                    a.id = reused;
                replacements[previous] = a.id;
            }
        } else
            scene.assets.push_back(a);
    }
    for (auto &a : prefab.assets)
        if (replacements.count(a.id))
            a.id = replacements.at(a.id);
    for (auto &o : prefab.objects)
        if (replacements.count(o.asset))
            o.asset = replacements.at(o.asset);
    mergeMaterials(scene, prefab);
    return prefab;
}
SceneObject mapped(SceneObject o, const Map &mapping) {
    remapBehavior(o,mapping,true);
    o.id = mapping.at(o.id);
    o.parent = o.parent.empty() ? std::string{} : mapping.at(o.parent);
    return o;
}
template<class T> bool fieldEqual(const T &a,const T &b) { return a==b; }
bool fieldEqual(float a,float b) { return std::abs(a-b)<.00001f; }
bool fieldEqual(Vector3 a,Vector3 b) { return near(a,b); }
bool fieldEqual(Quaternion a,Quaternion b) { return sameRotation(a,b); }
bool fieldEqual(Color a,Color b) { return ColorToInt(a)==ColorToInt(b); }
template<class T> std::string displayValue(const T &v) {
    std::ostringstream out;
    if constexpr (std::is_same_v<T,Vector3>) out << v.x << ", " << v.y << ", " << v.z;
    else if constexpr (std::is_same_v<T,Quaternion>) out << v.x << ", " << v.y << ", " << v.z << ", " << v.w;
    else if constexpr (std::is_same_v<T,Color>) out << int(v.r) << ", " << int(v.g) << ", " << int(v.b) << ", " << int(v.a);
    else if constexpr (std::is_same_v<T,std::optional<AudioGroup>>) out << (!v ? "Automatico" : *v == AudioGroup::Environment ? "Ambiente" : *v == AudioGroup::Steps ? "Passos" : "Interacoes");
    else if constexpr (std::is_same_v<T,FootSurface>) out << (v == FootSurface::Grass ? "Grama" : v == FootSurface::Stone ? "Pedra" : "Madeira");
    else if constexpr (std::is_enum_v<T>) out << int(v);
    else if constexpr (std::is_same_v<T,bool>) out << (v ? "Sim" : "Nao");
    else out << v;
    return out.str();
}
struct Field {
    const char *name;
    std::function<std::string(const SceneObject&)> value;
    bool placement;
    std::function<bool(const SceneObject&)> available;
    std::function<bool(const SceneObject&,const SceneObject&)> equal;
    std::function<void(SceneObject&,const SceneObject&)> copy;
};
template<class T> Field direct(const char *name,T SceneObject::*member,bool placement=false) {
    return {name,[member](const auto &o){return displayValue(o.*member);},placement,[](const auto&){return true;},
            [member](const auto &a,const auto &b){return fieldEqual(a.*member,b.*member);},
            [member](auto &a,const auto &b){a.*member=b.*member;}};
}
template<class C,class T> Field component(const char *name,std::optional<C> SceneObject::*part,T C::*member) {
    return {name,[=](const auto &o){return displayValue((o.*part).value().*member);},false,[part](const auto &o){return (o.*part).has_value();},
            [=](const auto &a,const auto &b){return fieldEqual((a.*part).value().*member,(b.*part).value().*member);},
            [=](auto &a,const auto &b){(a.*part).value().*member=(b.*part).value().*member;}};
}
template<class T> Field colliderField(const char *name,T BoxColliderOptions::*member) {
    return {name,[member](const auto &o){return displayValue(o.boxCollider.*member);},false,[](const auto &o){return o.collision;},
            [member](const auto &a,const auto &b){return fieldEqual(a.boxCollider.*member,b.boxCollider.*member);},
            [member](auto &a,const auto &b){a.boxCollider.*member=b.boxCollider.*member;}};
}
const std::vector<Field> &fields() {
    using O=SceneObject;
    static const std::vector<Field> catalog{
        direct("Nome",&O::name),direct("Posicao",&O::position,true),direct("Rotacao",&O::rotation,true),direct("Escala",&O::scale,true),
        direct("Ponto de entrada",&O::entryPoint),
        colliderField("Colisao | Ativa",&BoxColliderOptions::enabled),
        colliderField("Colisao | Centro",&BoxColliderOptions::center),
        colliderField("Colisao | Dimensoes",&BoxColliderOptions::size),
        colliderField("Colisao | Superficie",&BoxColliderOptions::surface),
        component("Luz | Intensidade",&O::pointLight,&PointLightOptions::intensity),
        component("Luz | Alcance",&O::pointLight,&PointLightOptions::range),
        component("Luz | Cor",&O::pointLight,&PointLightOptions::color),
        component("Luz | Ativa",&O::pointLight,&PointLightOptions::enabled),
        component("Audio | Volume",&O::audioSource,&AudioSourceOptions::volume),
        component("Audio | Alcance",&O::audioSource,&AudioSourceOptions::range),
        component("Audio | Distancia minima",&O::audioSource,&AudioSourceOptions::minDistance),
        component("Audio | Grupo",&O::audioSource,&AudioSourceOptions::group),
        component("Audio | Repetir",&O::audioSource,&AudioSourceOptions::looping),
        component("Audio | Espacial",&O::audioSource,&AudioSourceOptions::spatial),
        component("Audio | Ativo",&O::audioSource,&AudioSourceOptions::enabled),
        component("Audio | Inicio automatico",&O::audioSource,&AudioSourceOptions::autoPlay),
        component("Fisica | Ativa",&O::rigidBody,&RigidBodyOptions::enabled),
        component("Fisica | Bloqueio de rotacao",&O::rigidBody,&RigidBodyOptions::lockRotation),
        component("Fisica | Gravidade",&O::rigidBody,&RigidBodyOptions::gravityScale),
        component("Fisica | Amortecimento linear",&O::rigidBody,&RigidBodyOptions::linearDamping),
        component("Fisica | Amortecimento angular",&O::rigidBody,&RigidBodyOptions::angularDamping),
        component("Fisica | Velocidade inicial",&O::rigidBody,&RigidBodyOptions::velocity),
        component("Fisica | Massa",&O::rigidBody,&RigidBodyOptions::mass),
        component("Fisica | Atrito",&O::rigidBody,&RigidBodyOptions::friction),
        component("Fisica | Restituicao",&O::rigidBody,&RigidBodyOptions::restitution),
        component("Coletavel | Nome",&O::collectible,&CollectibleOptions::name),
        component("Coletavel | Alcance",&O::collectible,&CollectibleOptions::reach),
        component("Coletavel | Cor",&O::collectible,&CollectibleOptions::color),
        component("Coletavel | Tipo",&O::collectible,&CollectibleOptions::kind),
        component("Coletavel | Ativo",&O::collectible,&CollectibleOptions::enabled),
        component("Comportamento | Ativo",&O::behavior,&BehaviorOptions::enabled),
        component("Comportamento | Interagir",&O::behavior,&BehaviorOptions::interactable),
        component("Comportamento | Estado inicial",&O::behavior,&BehaviorOptions::initialState),
        component("Comportamento | Uso unico",&O::behavior,&BehaviorOptions::once),
        component("Comportamento | Somente jogador",&O::behavior,&BehaviorOptions::playerOnly),
        component("Comportamento | Aviso",&O::behavior,&BehaviorOptions::prompt),
        component("Comportamento | Alcance",&O::behavior,&BehaviorOptions::reach),
        component("Comportamento | Intervalo",&O::behavior,&BehaviorOptions::cooldown)
    };
    return catalog;
}
} // namespace
std::vector<std::string> prefabFieldChanges(const SceneDocument &scene,const std::string &id) {
    std::vector<std::string> result;
    const auto *obj=find(scene,id);
    if(!obj) return result;
    for(const auto &link:scene.prefabs) for(const auto &b:link.bindings) if(b.object==id) {
        for(const auto &f:fields())
            if(!(f.placement && id==link.root) && f.available(*obj) && f.available(b.base) && !f.equal(*obj,b.base))
                result.emplace_back(f.name);
        return result;
    }
    return result;
}
std::string prefabFieldValue(const SceneObject &object,const std::string &field) {
    for (const auto &f : fields()) if (field == f.name && f.available(object)) return f.value(object);
    return {};
}
void transferPrefabField(SceneDocument &scene,SceneDocument &source,const std::string &id,
                         const std::string &name,bool publish) {
    const auto changes=prefabFieldChanges(scene,id);
    check(std::find(changes.begin(),changes.end(),name)!=changes.end(),"A propriedade nao tem ajuste individual.");
    const auto &f=*std::find_if(fields().begin(),fields().end(),[&](const auto &field){return name==field.name;});
    auto *obj=find(scene,id);
    for(auto &link:scene.prefabs) for(auto &b:link.bindings) if(b.object==id) {
        editable(scene,{link.root});
        auto *original=find(source,b.base.id);
        check(source.prefabId==link.resource && original && f.available(*original) && f.equal(*original,b.base),
              "A base desta propriedade mudou. Atualize a instancia.");
        if(publish) {
            f.copy(*original,*obj);
            f.copy(b.base,*obj);
        } else f.copy(*obj,*original);
        source.validate();
        scene.validate();
        return;
    }
    throw std::runtime_error("Vinculo ausente.");
}
void validatePrefabLinks(const SceneDocument &scene) {
    check(scene.prefabId.size() < 128 && scene.prefabs.size() <= 1000,
          "Metadados de prefab excedem os limites.");
    if (!scene.prefabId.empty()) {
        const auto id = sourceRoot(scene);
        const auto *root = find(scene, id);
        check(root->group && near(root->position, {}) && near(root->scale, {1, 1, 1}) &&
                  sameRotation(root->rotation, {0, 0, 0, 1}),
              "Raiz do prefab deve ser um grupo com transformacao identidade.");
    }
    if (scene.prefabs.empty())
        return;
    check(scene.prefabId.empty(), "Prefabs aninhados nao sao suportados nesta versao.");
    const SceneGraph graph(scene);
    std::unordered_set<std::string> roots, owned;
    std::size_t total = 0;
    for (const auto &p : scene.prefabs) {
        check(!p.root.empty() && roots.insert(p.root).second && find(scene, p.root) &&
                  find(scene, p.root)->group && !p.resource.empty() && p.resource.size() < 128 &&
                  p.file.is_absolute() && p.file.extension() == ".json" && p.revision.size() == 64 &&
                  !p.bindings.empty(),
              "Vinculo de prefab invalido; preserve a raiz ou desvincule antes.");
        total += p.bindings.size();
        check(total <= 10000, "Muitos vinculos de prefab na cena.");
        SceneDocument baseline;
        baseline.assets = scene.assets;
        baseline.materials = scene.materials;
        std::unordered_set<std::string> sources;
        bool hasRoot = false;
        for (const auto &b : p.bindings) {
            check(!b.object.empty() && b.object.size() < 128 && owned.insert(b.object).second &&
                      sources.insert(b.base.id).second,
                  "Objeto pertence a mais de uma instancia ou vinculo duplicado.");
            if (find(scene, b.object))
                check(graph.descendant(b.object, p.root),
                      "Objeto saiu da instancia. Desvincule o prefab antes de mover "
                      "para fora.");
            if (b.object == p.root) {
                check(b.base.parent.empty(), "Raiz da base invalida.");
                hasRoot = true;
            }
            baseline.objects.push_back(b.base);
        }
        check(hasRoot, "Raiz nao registrada no prefab.");
        baseline.validate();
    }
    for (const auto &a : scene.prefabs)
        for (const auto &b : scene.prefabs)
            if (a.root != b.root)
                check(!graph.descendant(a.root, b.root),
                      "Instancias aninhadas nao sao suportadas. Desvincule antes.");
}
const PrefabInstance *prefabFor(const SceneDocument &scene, const std::string &object) {
    if (!find(scene, object))
        return nullptr;
    const SceneGraph graph(scene);
    for (const auto &p : scene.prefabs)
        if (graph.descendant(object, p.root))
            return &p;
    return nullptr;
}
PrefabOverrides prefabOverrides(const SceneDocument &scene, const std::string &root,
                                const std::string &inspected) {
    const auto link = std::find_if(scene.prefabs.begin(), scene.prefabs.end(),
                                   [&](const auto &p) { return p.root == root; });
    check(link != scene.prefabs.end(), "Instancia de prefab ausente.");
    const SceneGraph graph(scene);
    std::unordered_map<std::string, const SceneObject *> objects;
    for (const auto &o : scene.objects)
        objects.emplace(o.id, &o);
    Map mapping;
    std::unordered_set<std::string> bound;
    for (const auto &b : link->bindings) {
        mapping.emplace(b.base.id, b.object);
        bound.insert(b.object);
    }
    PrefabOverrides out;
    for (const auto &b : link->bindings) {
        const auto found = objects.find(b.object);
        if (found == objects.end()) {
            ++out.removed;
            continue;
        }
        const auto &current = *found->second;
        const auto prior = mapped(b.base, mapping);
        std::vector<std::string> fields;
        const auto changed = [&](bool different, const char *name) {
            if (different)
                fields.emplace_back(name);
        };
        if (b.object != root) {
            changed(!near(current.position, prior.position), "Posicao");
            changed(!sameRotation(current.rotation, prior.rotation), "Rotacao");
            changed(!near(current.scale, prior.scale), "Escala");
            changed(current.parent != prior.parent, "Pai");
        }
        changed(current.name != prior.name, "Nome");
        changed(!modelEqual(current, prior), "Modelo");
        changed(!sameMaterialBindings(current, prior), "Materiais");
        changed(!collisionEqual(current, prior), "Colisao");
        changed(!sameRigidBody(current, prior), "Corpo fisico");
        changed(!samePointLight(current, prior), "Luz pontual");
        changed(!sameAudioSource(current.audioSource,prior.audioSource),"Fonte sonora");
        changed(!sameBehavior(current.behavior,prior.behavior),"Comportamento");
        changed(current.entryPoint!=prior.entryPoint,"Ponto de entrada");
        changed(!sameCollectible(current.collectible,prior.collectible),"Coletavel");
        changed(current.editorHidden != prior.editorHidden, "Visibilidade no editor");
        changed(current.editorLocked != prior.editorLocked, "Bloqueio no editor");
        if (!fields.empty())
            ++out.modified;
        if (b.object == inspected)
            out.properties = std::move(fields);
    }
    for (const auto &id : graph.subtree({root}))
        if (!bound.count(id)) {
            ++out.added;
            if (id == inspected)
                out.properties = {"Objeto adicionado localmente"};
        }
    return out;
}
SceneDocument makePrefab(const SceneDocument &scene, const std::vector<std::string> &ids,
                         const std::string &name) {
    scene.validate();
    editable(scene, ids);
    check(!name.empty() && name.size() <= 120, "Nome do prefab invalido.");
    const SceneGraph graph(scene);
    const auto selected = graph.subtree(ids), roots = graph.roots(ids);
    SceneDocument out;
    out.name = name;
    out.prefabId = newSceneId();
    SceneObject root;
    root.id = newSceneId();
    root.name = name;
    root.group = true;
    out.objects.push_back(root);
    auto bounds = graph.bounds(graph.index(roots.front()));
    for (const auto &id : roots) {
        const auto box = graph.bounds(graph.index(id));
        bounds.min = Vector3Min(bounds.min, box.min);
        bounds.max = Vector3Max(bounds.max, box.max);
    }
    auto center = Vector3Scale(Vector3Add(bounds.min, bounds.max), .5f);
    center.y = bounds.min.y; // pivot at the base, so insertion at Y=0 rests on the ground
    for (const auto &id : selected) {
        auto o = scene.objects[graph.index(id)];
        source(o);
        if (std::find(roots.begin(), roots.end(), id) != roots.end()) {
            check(decomposeTransform(
                      MatrixMultiply(graph.world(id), MatrixTranslate(-center.x, -center.y, -center.z)), o),
                  "A selecao compoe cisalhamento. Selecione tambem o pai ou use escala "
                  "uniforme.");
            o.parent = root.id;
        }
        out.objects.push_back(o);
    }
    for (const auto &a : scene.assets)
        if (std::any_of(out.objects.begin(), out.objects.end(),
                        [&](const auto &o) { return o.asset == a.id; }))
            out.assets.push_back(a);
    out.materials = scene.materials;
    retainUsedMaterials(out);
    Map internal; for(const auto &o:out.objects) internal[o.id]=o.id;
    for(auto &o:out.objects) remapBehavior(o,internal,true);
    out.validate();
    return out;
}
SceneDocument loadPrefab(const std::filesystem::path &file) {
    auto prefab = SceneDocument::load(file);
    sourceRoot(prefab);
    return prefab;
}
std::string instantiatePrefab(SceneDocument &scene, const SceneDocument &input,
                              const std::filesystem::path &file, Vector3 position) {
    input.validate();
    sourceRoot(input);
    auto next = scene;
    auto prefab = mergeAssets(next, input);
    Map mapping;
    for (const auto &o : prefab.objects)
        mapping[o.id] = newSceneId();
    PrefabInstance link;
    link.file = std::filesystem::absolute(file).lexically_normal();
    link.resource = prefab.prefabId;
    link.root = mapping.at(sourceRoot(prefab));
    link.revision = modelFileHash(file);
    for (const auto &base : prefab.objects) {
        auto o = mapped(base, mapping);
        local(o);
        if (o.id == link.root)
            o.position = position;
        next.objects.push_back(o);
        link.bindings.push_back({o.id, base});
    }
    next.prefabs.push_back(link);
    next.validate();
    scene = std::move(next);
    return link.root;
}
void updatePrefab(SceneDocument &scene, const std::string &root, const SceneDocument &input, bool preserve,
                  const std::string &revision) {
    scene.validate();
    input.validate();
    sourceRoot(input);
    editable(scene, {root});
    const auto *ptr = prefabFor(scene, root);
    check(ptr && ptr->root == root, "Selecione a raiz de uma instancia.");
    const auto old = *ptr;
    check(old.resource == input.prefabId,
          "O arquivo foi substituido por outro prefab. Desvincule ou escolha a "
          "origem correta.");
    auto next = scene;
    auto prefab = mergeAssets(next, input);
    Map mapping;
    std::unordered_map<std::string, SceneObject> bases;
    for (const auto &b : old.bindings) {
        mapping[b.base.id] = b.object;
        bases[b.base.id] = b.base;
    }
    for (const auto &o : prefab.objects)
        if (!mapping.count(o.id))
            mapping[o.id] = newSceneId();
    check(mapping.at(sourceRoot(prefab)) == root,
          "A raiz da origem mudou. Recrie a instancia para preservar seus dados.");
    const auto graph = SceneGraph(scene);
    const auto subtree = graph.subtree({root});
    std::unordered_set<std::string> previous;
    for (const auto &id : subtree)
        previous.insert(id);
    PrefabInstance updated = old;
    updated.bindings.clear();
    updated.revision = revision;
    std::unordered_set<std::string> incoming, suppressed;
    const SceneGraph sourceGraph(prefab);
    for (const auto i : sourceGraph.order()) {
        const auto &base = prefab.objects[i];
        const auto id = mapping.at(base.id);
        const auto *current = find(scene, id);
        bool omit = preserve && bases.count(base.id) && !current;
        if (preserve && !base.parent.empty() && suppressed.count(base.parent)) {
            if (!current || current->parent == mapping.at(base.parent))
                omit = true;
        }
        updated.bindings.push_back({id, base});
        if (omit) {
            suppressed.insert(base.id);
            continue;
        }
        auto o = mapped(base, mapping);
        if (current) {
            if (preserve && bases.count(base.id)) {
                const auto prior = mapped(bases.at(base.id), mapping);
                const auto incomingFields=o;
                if (!near(current->position, prior.position))
                    o.position = current->position;
                if (!sameRotation(current->rotation, prior.rotation))
                    o.rotation = current->rotation;
                if (!near(current->scale, prior.scale))
                    o.scale = current->scale;
                if (current->parent != prior.parent)
                    o.parent = current->parent;
                if (current->name != prior.name)
                    o.name = current->name;
                if (!modelEqual(*current, prior)) {
                    o.asset = current->asset;
                    o.modelEnabled = current->modelEnabled;
                }
                if (!sameMaterialBindings(*current, prior))
                    o.materials = current->materials;
                if(!sameAudioSource(current->audioSource,prior.audioSource))o.audioSource=current->audioSource;
                if(!sameBehavior(current->behavior,prior.behavior))o.behavior=current->behavior;
                if(!sameCollectible(current->collectible,prior.collectible))o.collectible=current->collectible;
                if(current->entryPoint!=prior.entryPoint)o.entryPoint=current->entryPoint;
                if (!samePointLight(*current, prior))
                    o.pointLight = current->pointLight;
                if (o.asset.empty())
                    o.materials.clear();
                if (!sameRigidBody(*current, prior)) {
                    o.rigidBody = current->rigidBody;
                    o.bodyOverride = true;
                }
                if (!collisionEqual(*current, prior)) {
                    o.collision = current->collision;
                    o.boxCollider = current->boxCollider;
                }
                // A local change to one component field must not mask incoming sibling fields.
                for(const auto &f:fields())
                    if(f.available(prior) && f.available(*current) && f.available(incomingFields) &&
                       f.available(o) && f.equal(*current,prior)) f.copy(o,incomingFields);
                if (current->editorHidden != prior.editorHidden)
                    o.editorHidden = current->editorHidden;
                if (current->editorLocked != prior.editorLocked)
                    o.editorLocked = current->editorLocked;
            }
            if (id == root) {
                o.parent = current->parent;
                o.position = current->position;
                o.rotation = current->rotation;
                o.scale = current->scale;
            }
        }
        local(o);
        incoming.insert(id);
        if (auto *target = find(next, id))
            *target = o;
        else
            next.objects.push_back(o);
    }
    std::unordered_set<std::string> remove;
    if (!preserve) {
        for (const auto &id : previous)
            if (!incoming.count(id))
                remove.insert(id);
    } else
        for (const auto &b : old.bindings) {
            if (!find(scene, b.object) || incoming.count(b.object) || suppressed.count(b.base.id))
                continue;
            // Nodes removed at source stay local if edited; otherwise remove them.
            const auto &current = *find(scene, b.object);
            const auto prior = mapped(b.base, mapping);
            if (transformEqual(current, prior) && current.parent == prior.parent &&
                current.name == prior.name && modelEqual(current, prior) && samePointLight(current, prior) &&
                sameMaterialBindings(current, prior) && collisionEqual(current, prior) &&
                sameRigidBody(current, prior) && sameAudioSource(current.audioSource,prior.audioSource) && sameBehavior(current.behavior,prior.behavior) && current.entryPoint==prior.entryPoint && sameCollectible(current.collectible,prior.collectible) && current.editorHidden == prior.editorHidden &&
                current.editorLocked == prior.editorLocked)
                remove.insert(b.object);
        }
    // Preserve necessary missing parents as empty proxies for local additions.
    if (preserve) {
        bool changed = true;
        while (changed) {
            changed = false;
            for (const auto &o : next.objects)
                if (!remove.count(o.id) && remove.count(o.parent)) {
                    auto *parent = find(next, o.parent);
                    check(parent, "Pai da instancia ausente.");
                    parent->asset.clear();
                    parent->materials.clear();
                    parent->collision = false;
                    parent->group = true;
                    parent->pointLight.reset();
                    parent->audioSource.reset();
                    parent->behavior.reset();
                    parent->entryPoint=false;
                    parent->collectible.reset();
                    parent->rigidBody.reset();
                    remove.erase(parent->id);
                    changed = true;
                }
        }
    }
    next.objects.erase(std::remove_if(next.objects.begin(), next.objects.end(),
                                      [&](const auto &o) { return remove.count(o.id); }),
                       next.objects.end());
    for (auto &p : next.prefabs)
        if (p.root == root)
            p = std::move(updated);
    next.validate();
    scene = std::move(next);
}
void prunePrefabLinks(SceneDocument &scene) {
    scene.prefabs.erase(std::remove_if(scene.prefabs.begin(), scene.prefabs.end(),
                                       [&](const auto &p) { return !find(scene, p.root); }),
                        scene.prefabs.end());
}
void detachPrefab(SceneDocument &scene, const std::string &root) {
    editable(scene, {root});
    const auto count = scene.prefabs.size();
    scene.prefabs.erase(std::remove_if(scene.prefabs.begin(), scene.prefabs.end(),
                                       [&](const auto &p) { return p.root == root; }),
                        scene.prefabs.end());
    check(scene.prefabs.size() != count, "Instancia nao encontrada.");
}
SceneDocument prefabFromInstance(const SceneDocument &scene, const std::string &root,
                                 PrefabInstance *published) {
    scene.validate();
    editable(scene, {root});
    const auto *link = prefabFor(scene, root);
    check(link && link->root == root, "Selecione uma instancia para publicar.");
    const SceneGraph graph(scene);
    Map mapping;
    for (const auto &b : link->bindings)
        mapping[b.object] = b.base.id;
    for (const auto &id : graph.subtree({root}))
        if (!mapping.count(id))
            mapping[id] = newSceneId();
    SceneDocument out;
    out.prefabId = link->resource;
    if (published) {
        *published = *link;
        published->bindings.clear();
    }
    out.name = find(scene, root)->name;
    for (const auto &id : graph.subtree({root})) {
        auto o = *find(scene, id);
        remapBehavior(o,mapping,true);
        o.id = mapping.at(id);
        o.parent = id == root ? std::string{} : mapping.at(o.parent);
        if (id == root) {
            o.position = {};
            o.rotation = {0, 0, 0, 1};
            o.scale = {1, 1, 1};
        }
        source(o);
        if (published)
            published->bindings.push_back({id, o});
        out.objects.push_back(o);
    }
    for (const auto &a : scene.assets)
        if (std::any_of(out.objects.begin(), out.objects.end(),
                        [&](const auto &o) { return o.asset == a.id; }))
            out.assets.push_back(a);
    out.materials = scene.materials;
    retainUsedMaterials(out);
    Map internal; for(const auto &o:out.objects) internal[o.id]=o.id;
    for(auto &o:out.objects) remapBehavior(o,internal,true);
    out.validate();
    return out;
}
} // namespace engine
