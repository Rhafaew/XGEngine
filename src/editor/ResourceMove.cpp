#include "editor/ResourceMove.hpp"
#include "editor/DistributionBuild.hpp"
#include "editor/ProjectBrowser.hpp"
#include "editor/SceneFiles.hpp"
#include "editor/TextSearch.hpp"
#include "engine/AssetLibrary.hpp"
#include "engine/DocumentJson.hpp"
#include <algorithm>
#ifdef _WIN32
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#define NOGDI
#define NOUSER
#include <windows.h>
#endif

namespace editor {
namespace fs=std::filesystem;
using Json=nlohmann::json;
namespace {
void check(bool ok,const std::string &message) {
    if(!ok) throw std::runtime_error(message);
}
void visiblePath(const fs::path &relative) {
    check(!relative.empty() && !relative.has_root_path(),"Informe um caminho relativo ao projeto.");
    for(const auto &part:relative) {
        auto name=part.u8string();
        check(!name.empty() && name.front()!='.' && validSceneName(name)==name,
              "Use uma pasta visivel e um nome valido dentro do projeto.");
    }
}
constexpr auto limit=engine::SceneDocument::maxFileBytes;
}

ResourceMove previewResourceMove(const fs::path &manifest,const fs::path &source) {
    ResourceMove plan;
    plan.project=fs::absolute(manifest).lexically_normal();
    const auto root=plan.project.parent_path();
    plan.source=fs::absolute(source).lexically_normal();
    visiblePath(plan.source.lexically_relative(root));
    engine::requireResourceDestination(plan.source,root);
    const auto ext=folded(source.extension().u8string());
    check(ext==".glb" || ext==".png" || ext==".wav","Selecione um GLB, PNG ou WAV.");
    plan.hash=engine::modelFileHash(source);
    const auto index=scanRepairResources(manifest);
    if(!index.warnings.empty()) throw std::runtime_error("Consulta incompleta: "+index.warnings.front());
    auto use=[&](const fs::path &doc,const fs::path &base,const FileRevision &rev)->ResourceMoveUse& {
        auto &entry=plan.uses[doc];
        entry.document=doc; entry.base=base; entry.revision=rev;
        return entry;
    };
    std::map<fs::path,FileRevision> prefabs;
    for(const auto &row:index.rows) {
        if(!sameEditorPath(row.file,source)) continue;
        check(!row.blenderSource,"Recurso usado por uma exportacao Blender: "+row.document.u8string());
        auto &entry=use(row.document,row.document.parent_path(),row.revision);
        for(const auto &field:row.uses) entry.fields[field.pointer]=field.label;
        entry.prefab=!engine::SceneDocument::load(row.document).prefabId.empty();
        if(entry.prefab) prefabs[row.document]=row.revision;
    }
    if(!prefabs.empty()) {
        ProjectBrowser browser;
        browser.setRoot(root);
        for(const auto &item:browser.entries()) {
            if(!opensScene(item.kind)) continue;
            const auto doc=root/item.relative;
            const auto revision=fileRevision(doc);
            const auto scene=engine::SceneDocument::load(doc);
            for(size_t i=0;i<scene.prefabs.size();++i) {
                const auto &instance=scene.prefabs[i];
                for(const auto &prefab:prefabs)
                    if(sameEditorPath(instance.file,prefab.first) && instance.revision==prefab.second.hash) {
                        check(item.kind!=ResourceKind::BlenderScene,"Instancia vinculada em origem Blender.");
                        use(doc,doc.parent_path(),revision).prefabRevisions["/prefabs/"+std::to_string(i)+"/revision"]=prefab.first;
                    }
            }
            requireRevision(doc,revision);
        }
    }
    const auto library=engine::AssetLibrary::open(root);
    for(size_t i=0;i<library.models().size();++i) {
        const auto &model=library.models()[i];
        if(!sameEditorPath(model.file,source)) continue;
        check(model.hash==plan.hash,"Conteudo diverge da biblioteca de modelos.");
        plan.libraryModel=true;
        use(library.manifest(),root,fileRevision(library.manifest())).fields["/models/"+std::to_string(i)+"/file"]="Biblioteca | "+model.name;
    }
    const auto settings=buildSettingsFile(manifest);
    if(fs::exists(settings)) {
        const auto icon=loadBuildSettings(manifest).icon;
        if(!icon.empty() && sameEditorPath(icon,source))
            use(settings,root,fileRevision(settings)).fields["/icon"]="Icone do jogo";
    }
    return plan;
}

namespace {
constexpr size_t journalLimit=256u*1024*1024;
fs::path journalFile(const fs::path &root) { return root/".engine/resource-move.json"; }

void recoverLocked(const fs::path &root) {
    const auto file=journalFile(root);
    engine::requireResourceDestination(file,root);
    if(!fs::exists(file)) return;
    const auto record=engine::readDocumentJson(file,journalLimit);
    check(record.at("version")==1,"Versao desconhecida do registro de movimento.");
    const auto resource=[&](const char *key) {
        const auto relative=fs::u8path(record.at(key).get<std::string>());
        visiblePath(relative);
        const auto ext=folded(relative.extension().u8string());
        check(ext==".png" || ext==".glb" || ext==".wav","Tipo de recurso invalido no registro.");
        engine::requireResourceDestination(root/relative,root);
        return root/relative;
    };
    const auto source=resource("source"), dest=resource("destination");
    check(!sameEditorPath(source,dest),"Origem e destino coincidem no registro.");
    const auto id=record.at("id").get<std::string>();
    check(!id.empty() && id.size()<=64 && id.find_first_not_of("0123456789abcdef-")==std::string::npos,"Identificador de movimento invalido.");
    const auto stage=dest.parent_path()/(".move-"+id+".tmp");
    engine::requireResourceDestination(stage,root);
    const auto hash=record.at("hash").get<std::string>();
    const bool rollback=fs::exists(source);
    const bool publishing=record.at("publishing").get<bool>();
    const bool ownsDestination=publishing && fs::exists(dest) &&
        (!fs::exists(stage) || fs::equivalent(stage,dest));
    check(rollback || ownsDestination,"Origem ausente antes da publicacao. Registro preservado.");
    check(engine::modelFileHash(rollback?source:dest)==hash,"Conflito no recurso. Registro preservado: "+file.u8string());
    if(ownsDestination) check(engine::modelFileHash(dest)==hash,"O destino foi alterado. Registro preservado: "+dest.u8string());
    struct Restore {fs::path path; const std::string *original; FileRevision expected;};
    std::vector<Restore> restore;
    check(record.at("documents").is_array(),"Lista de documentos invalida.");
    for(const auto &entry:record.at("documents")) {
        const auto relative=fs::u8path(entry.at("path").get<std::string>());
        if(relative!=".engine/asset-library.json" && relative!=".engine/build-settings.json")
            visiblePath(relative);
        const auto path=root/relative;
        engine::requireResourceDestination(path,root);
        check(folded(path.extension().u8string())==".json","Documento de recuperacao invalido.");
        const auto &original=entry.at("original").get_ref<const std::string&>();
        const auto before=textRevision(original);
        check(before.hash==entry.at("before"),"Backup de documento alterado.");
        const auto current=fileRevision(path);
        if(rollback && current==before) continue;
        check(current.exists && current.hash==entry.at("after"),"Edicao externa preservada. Confira o documento e o registro de movimento: "+path.u8string());
        if(rollback) restore.push_back({path,&original,current});
    }
    for(const auto &item:restore) {
        requireRevision(item.path,item.expected);
        engine::atomicWriteText(item.path,*item.original,limit);
    }
    if(rollback && ownsDestination) fs::remove(dest);
    fs::remove(stage);
    fs::remove(file);
}
}

void recoverResourceMove(const fs::path &manifest) {
    const auto root=fs::absolute(manifest).parent_path();
    if(!fs::exists(journalFile(root))) return;
    const auto write=root/".engine/editor-write.lock", build=root/".engine/build-settings.lock";
    engine::requireResourceDestination(write,root);
    engine::requireResourceDestination(build,root);
    FileLock editorLock(write);
    FileLock buildLock(build);
    recoverLocked(root);
}

void moveProjectResource(const ResourceMove &plan,const fs::path &relative) {
    visiblePath(relative);
    const auto root=plan.project.parent_path(), dest=root/relative;
    engine::requireResourceDestination(dest,root);
    check(fs::is_directory(dest.parent_path()),"Escolha uma pasta de destino existente.");
    check(folded(dest.extension().u8string())==folded(plan.source.extension().u8string()),"Mantenha a extensao do recurso.");
    if(folded(dest.extension().u8string())==".glb") {
        const auto character=[](const fs::path &file){return folded(file.stem().extension().u8string())==".character";};
        check(character(dest)==character(plan.source),"Preserve o tipo do modelo: personagens usam .character.glb.");
    }
    check(!fs::exists(dest),"Escolha outro nome: o destino ja existe.");
    if(plan.libraryModel) check(engine::pathInside(dest,root/"Assets/Models"),"Modelos catalogados devem permanecer em Assets/Models.");
    const auto lockPath=root/".engine/editor-write.lock";
    engine::requireResourceDestination(lockPath,root);
    FileLock lock(lockPath);
    const auto settingsLock=root/".engine/build-settings.lock";
    engine::requireResourceDestination(settingsLock,root);
    FileLock buildLock(settingsLock);
    check(!fs::exists(journalFile(root)),"Movimento pendente. Reabra o projeto para recuperar.");
    const auto fresh=previewResourceMove(plan.project,plan.source);
    check(fresh.hash==plan.hash && fresh.uses.size()==plan.uses.size(),"Recurso ou dependencias mudaram. Reabra a previa.");
    for(const auto &[doc,use]:plan.uses) {
        const auto it=fresh.uses.find(doc);
        check(it!=fresh.uses.end() && it->second.fields==use.fields && it->second.prefabRevisions==use.prefabRevisions &&
              it->second.revision==use.revision,"Dependencias mudaram. Reabra a previa.");
        engine::requireResourceDestination(doc,root);
    }
    struct Edit {const ResourceMoveUse *use; std::string original; std::string updated;};
    std::vector<Edit> edits;
    for(const auto &[doc,use]:plan.uses)
        edits.push_back({&use,engine::readDocumentText(doc,limit),{}});
    std::stable_sort(edits.begin(),edits.end(),[](const Edit &a,const Edit &b){return a.use->prefab>b.use->prefab;});
    std::map<fs::path,std::string> revisions;
    const auto id=engine::newSceneId();
    const auto stage=dest.parent_path()/(".move-"+id+".tmp");
    const auto journal=journalFile(root);
    engine::requireResourceDestination(journal,root);
    engine::requireResourceDestination(stage,root);
    check(!fs::exists(stage),"Arquivo temporario em uso.");
    Json record={{"version",1},{"publishing",false},{"id",id},{"hash",plan.hash},
        {"source",plan.source.lexically_relative(root).generic_u8string()},
        {"destination",relative.generic_u8string()},{"documents",Json::array()}};
    for(auto &edit:edits) {
            const auto &use=*edit.use;
            auto json=engine::parseDocumentJson(edit.original,use.document.u8string(),limit);
            for(const auto &[pointer,label]:use.fields) {
                auto &value=json.at(Json::json_pointer(pointer));
                check(sameEditorPath(use.base/fs::u8path(value.get<std::string>()),plan.source),"Referencia divergente: "+label);
                value=dest.lexically_relative(use.base).generic_u8string();
            }
            for(const auto &[pointer,prefab]:use.prefabRevisions)
                json.at(Json::json_pointer(pointer))=revisions.at(prefab);
            const auto updated=json.dump(2)+"\n";
            if(use.base==use.document.parent_path()) engine::SceneDocument::parse(updated,use.document);
            const auto after=textRevision(updated);
            record["documents"].push_back({{"path",use.document.lexically_relative(root).generic_u8string()},
                {"original",edit.original},{"before",use.revision.hash},{"after",after.hash}});
            edit.updated=updated;
            if(use.prefab) revisions[use.document]=after.hash;
    }
    engine::atomicWriteText(journal,record.dump(),journalLimit);
    try {
        fs::copy_file(plan.source,stage);
        check(engine::modelFileHash(stage)==plan.hash,"O recurso mudou durante a copia.");
        for(const auto &edit:edits) {
            requireRevision(edit.use->document,edit.use->revision);
            engine::atomicWriteText(edit.use->document,edit.updated,limit);
        }
        check(engine::modelFileHash(plan.source)==plan.hash,"Origem alterada durante a operacao.");
        record["publishing"]=true;
        engine::atomicWriteText(journal,record.dump(),journalLimit);
#ifdef _WIN32
        check(MoveFileExW(stage.c_str(),dest.c_str(),MOVEFILE_WRITE_THROUGH)!=0,"Nao foi possivel publicar o destino.");
#else
        fs::create_hard_link(stage,dest);
        fs::remove(stage);
#endif
        check(fs::remove(plan.source),"Nao foi possivel remover a origem.");
    } catch(...) {
        recoverLocked(root);
        throw;
    }
    fs::remove(journal);
}
}
