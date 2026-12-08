#include "engine_next/world/MaterialLibrary.hpp"

#include <nlohmann/json.hpp>

#include <array>
#include <cmath>
#include <fstream>
#include <random>
#include <set>
#include <system_error>

namespace nova::world {
namespace {
using Json = nlohmann::json;
constexpr const char* materialCatalog = ".nova/Materials.json";
std::string makeId() {
    std::array<unsigned char, 16> bytes{}; std::random_device random;
    for (auto& byte : bytes) byte = static_cast<unsigned char>(random());
    bytes[6] = static_cast<unsigned char>((bytes[6] & 0x0f) | 0x40);
    bytes[8] = static_cast<unsigned char>((bytes[8] & 0x3f) | 0x80);
    constexpr char hex[] = "0123456789abcdef"; std::string id; id.reserve(36);
    for (std::size_t i=0; i<bytes.size(); ++i) { if(i==4||i==6||i==8||i==10) id.push_back('-'); id.push_back(hex[bytes[i]>>4]); id.push_back(hex[bytes[i]&15]); }
    return id;
}
bool finite(const Color4& c) { return std::isfinite(c.r)&&std::isfinite(c.g)&&std::isfinite(c.b)&&std::isfinite(c.a); }
bool unitColor(const Color4& c) { return finite(c)&&c.r>=0&&c.r<=1&&c.g>=0&&c.g<=1&&c.b>=0&&c.b<=1&&c.a>=0&&c.a<=1; }
bool valid(const Material& m) { return !m.id.empty()&&!m.name.empty()&&unitColor(m.baseColor)&&unitColor(m.emissiveColor)&&std::isfinite(m.metallic)&&m.metallic>=0&&m.metallic<=1&&std::isfinite(m.roughness)&&m.roughness>=0&&m.roughness<=1&&std::isfinite(m.emissiveStrength)&&m.emissiveStrength>=0&&m.emissiveStrength<=100; }
Json colorJson(const Color4& c) { return Json::array({c.r,c.g,c.b,c.a}); }
bool readColor(const Json& j, Color4& c) {
    if(!j.is_array()||j.size()!=4) return false;
    for(const auto& v:j) if(!v.is_number()) return false;
    c={j[0].get<double>(),j[1].get<double>(),j[2].get<double>(),j[3].get<double>()}; return unitColor(c);
}
std::filesystem::path lightingFile(const std::filesystem::path& worldPath) { auto p=worldPath; p.replace_extension(".lighting.json"); return p; }
bool atomicWrite(const std::filesystem::path& path, const std::string& data, std::string& error) {
    std::error_code ec; std::filesystem::create_directories(path.parent_path(), ec);
    if(ec){error="Não foi possível criar a pasta de configurações: "+ec.message();return false;}
    auto tmp=path;tmp+=".tmp";
    {std::ofstream out(tmp,std::ios::binary|std::ios::trunc);if(!out){error="Não foi possível criar arquivo temporário.";return false;}out.write(data.data(),static_cast<std::streamsize>(data.size()));out.flush();if(!out){error="Falha ao gravar arquivo temporário.";return false;}}
    std::error_code replaceError;
#ifdef _WIN32
    if(std::filesystem::exists(path,replaceError)){
        auto backup=path;backup+=".previous";std::filesystem::remove(backup,replaceError);replaceError.clear();
        std::filesystem::rename(path,backup,replaceError);
        if(replaceError){error="Não foi possível preservar o arquivo anterior: "+replaceError.message();return false;}
        std::filesystem::rename(tmp,path,replaceError);
        if(replaceError){std::error_code ignored;std::filesystem::rename(backup,path,ignored);error="Não foi possível substituir o arquivo: "+replaceError.message();return false;}
        std::filesystem::remove(backup,replaceError);
    } else std::filesystem::rename(tmp,path,replaceError);
#else
    std::filesystem::rename(tmp,path,replaceError);
#endif
    if(replaceError){error="Não foi possível substituir o arquivo: "+replaceError.message();return false;} return true;
}
}

Material createMaterial(std::string name) { Material material; material.id=makeId(); material.name=std::move(name); return material; }

MaterialLibraryResult loadMaterials(const std::filesystem::path& root) {
    std::ifstream in(root/materialCatalog,std::ios::binary); if(!in) return {{},{}};
    Json doc; try{in>>doc;}catch(const std::exception& e){return {{},std::string("Catálogo de materiais inválido: ")+e.what()};}
    if(!doc.is_object()||doc.value("version",0)!=1||!doc.contains("materials")||!doc["materials"].is_array()) return {{},"Versão ou estrutura do catálogo de materiais incompatível."};
    MaterialLibraryResult result;std::set<std::string> ids;
    for(const auto& item:doc["materials"]){
        Material m;
        try{m.id=item.at("id").get<std::string>();m.name=item.at("name").get<std::string>();m.metallic=item.at("metallic").get<double>();m.roughness=item.at("roughness").get<double>();m.emissiveStrength=item.at("emissive_strength").get<double>();}
        catch(const std::exception& e){return {{},std::string("Material inválido: ")+e.what()};}
        if(!readColor(item.value("base_color",Json{}),m.baseColor)||!readColor(item.value("emissive_color",Json{}),m.emissiveColor)||!valid(m)||!ids.insert(m.id).second) return {{},"Material contém valores inválidos ou ID duplicado."};
        result.materials.push_back(std::move(m));
    }
    return result;
}

bool saveMaterials(const std::filesystem::path& root,const std::vector<Material>& materials,std::string& error){
    Json list=Json::array();std::set<std::string> ids;
    for(const auto& m:materials){if(!valid(m)||!ids.insert(m.id).second){error="Material inválido ou ID duplicado.";return false;}list.push_back({{"id",m.id},{"name",m.name},{"base_color",colorJson(m.baseColor)},{"emissive_color",colorJson(m.emissiveColor)},{"metallic",m.metallic},{"roughness",m.roughness},{"emissive_strength",m.emissiveStrength}});}
    return atomicWrite(root/materialCatalog,Json{{"version",1},{"materials",list}}.dump(2)+"\n",error);
}

LightingResult loadLighting(const std::filesystem::path& worldPath){
    std::ifstream in(lightingFile(worldPath),std::ios::binary);if(!in)return {WorldLighting{}, {}};
    Json j;try{in>>j;}catch(const std::exception& e){return {{},std::string("Configuração de iluminação inválida: ")+e.what()};}
    if(!j.is_object()||j.value("version",0)!=1)return {{},"Versão da iluminação incompatível."};
    WorldLighting l;
    try{if(!readColor(j.at("ambient_color"),l.ambientColor)||!readColor(j.at("sun_color"),l.sunColor))return {{},"Cor da iluminação inválida."};l.ambientIntensity=j.at("ambient_intensity").get<double>();l.sunIntensity=j.at("sun_intensity").get<double>();l.sunAzimuth=j.at("sun_azimuth").get<double>();l.sunElevation=j.at("sun_elevation").get<double>();l.shadowsEnabled=j.at("shadows_enabled").get<bool>();}
    catch(const std::exception& e){return {{},std::string("Campos de iluminação inválidos: ")+e.what()};}
    if(!std::isfinite(l.ambientIntensity)||l.ambientIntensity<0||l.ambientIntensity>5||!std::isfinite(l.sunIntensity)||l.sunIntensity<0||l.sunIntensity>20||!std::isfinite(l.sunAzimuth)||l.sunAzimuth<0||l.sunAzimuth>360||!std::isfinite(l.sunElevation)||l.sunElevation<-10||l.sunElevation>90)return {{},"Intensidade ou direção da luz fora dos limites."};
    return {l,{}};
}
bool saveLighting(const std::filesystem::path& worldPath,const WorldLighting& l,std::string& error){
    if(!unitColor(l.ambientColor)||!unitColor(l.sunColor)||!std::isfinite(l.ambientIntensity)||l.ambientIntensity<0||l.ambientIntensity>5||!std::isfinite(l.sunIntensity)||l.sunIntensity<0||l.sunIntensity>20||!std::isfinite(l.sunAzimuth)||l.sunAzimuth<0||l.sunAzimuth>360||!std::isfinite(l.sunElevation)||l.sunElevation<-10||l.sunElevation>90){error="Configuração de iluminação inválida.";return false;}
    Json j{{"version",1},{"ambient_color",colorJson(l.ambientColor)},{"ambient_intensity",l.ambientIntensity},{"sun_color",colorJson(l.sunColor)},{"sun_intensity",l.sunIntensity},{"sun_azimuth",l.sunAzimuth},{"sun_elevation",l.sunElevation},{"shadows_enabled",l.shadowsEnabled}};
    return atomicWrite(lightingFile(worldPath),j.dump(2)+"\n",error);
}
} // namespace nova::world
