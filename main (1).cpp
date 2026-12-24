// ArchipelagoFNV - plugin xNVSE (v0.1)
// Puente por archivos entre el juego y el cliente de Archipelago.
//
// Comandos de script que registra (el índice entregado se guarda en la partida):
//   APSeedId              -> número del multiworld actual (0 si no hay cliente)
//   APHasItem <i>         -> 1 si existe el objeto número i
//   APItemForm <i>        -> ref del objeto i (0 si no tiene FormID en items_map.txt)
//   APItemCount <i>       -> cantidad
//   APSendCheck <n>, APSendLevel <n>, APSendGoal -> escriben en events.txt
//
// Ver README_BUILD.md. Las firmas del SDK de xNVSE cambian un poco entre versiones:
// ajusta includes/macros a la versión que uses.

#include <cstdlib>
#include <fstream>
#include <map>
#include <sstream>
#include <string>

#include "nvse/PluginAPI.h"
#include "nvse/CommandTable.h"
#include "nvse/GameAPI.h"
#include "nvse/GameForms.h"
#include "nvse/GameObjects.h"
#include "nvse/ParamInfos.h"

#define AP_DIR "Data\\NVSE\\Plugins\\ArchipelagoFNV\\"

struct ItemMapEntry { UInt32 formId; int count; };

static std::map<std::string, ItemMapEntry> g_itemMap;

static void Log(const std::string& s) {
    std::ofstream f(AP_DIR "ArchipelagoFNV.log", std::ios::app);
    f << s << "\n";
}

static std::string ReadAll(const char* path) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return "";
    std::ostringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

static void Append(const std::string& line) {
    std::ofstream f(AP_DIR "events.txt", std::ios::app);
    f << line << "\n";
}

static std::map<UInt32, int> g_containers;

// containers.txt: FormID|numero de check
static void LoadContainers() {
    std::ifstream f(AP_DIR "containers.txt");
    std::string line;
    while (std::getline(f, line)) {
        if (line.empty() || line[0] == '#') continue;
        size_t bar = line.find('|');
        if (bar == std::string::npos) continue;
        UInt32 id = strtoul(line.substr(0, bar).c_str(), NULL, 16);
        g_containers[id] = atoi(line.substr(bar + 1).c_str());
    }
}

static void LoadItemMap() {
    g_itemMap.clear();
    std::ifstream f(AP_DIR "items_map.txt");
    std::string line;
    while (std::getline(f, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty() || line[0] == '#') continue;
        size_t a = line.find('|');
        if (a == std::string::npos) continue;
        size_t b = line.find('|', a + 1);
        if (b == std::string::npos) continue;
        std::string name = line.substr(0, a);
        std::string hex = line.substr(a + 1, b - a - 1);
        std::string cnt = line.substr(b + 1);
        if (hex.empty()) continue;  // sin FormID: se ignora
        ItemMapEntry e;
        e.formId = (UInt32)strtoul(hex.c_str(), NULL, 16);
        e.count = atoi(cnt.c_str());
        if (e.count <= 0) e.count = 1;
        g_itemMap[name] = e;
    }
    Log("items_map.txt: " + std::to_string(g_itemMap.size()) + " entradas");
}

// Busca en commands.txt la línea que empieza por prefix y devuelve el resto.
static bool FindLine(const std::string& prefix, std::string& rest) {
    std::istringstream ss(ReadAll(AP_DIR "commands.txt"));
    std::string line;
    while (std::getline(ss, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.rfind(prefix, 0) == 0) {
            rest = line.substr(prefix.size());
            return true;
        }
    }
    return false;
}

static bool FindItem(int idx, std::string& name) {
    return FindLine("ITEM|" + std::to_string(idx) + "|", name);
}

// ---------------- Comandos ----------------
bool Cmd_APSeedId_Execute(COMMAND_ARGS) {
    *result = 0;
    std::string seed;
    if (!FindLine("SEED|", seed)) return true;
    UInt32 h = 0;
    for (unsigned char c : seed) h = (h * 31 + c) % 1000003;
    *result = h + 1;
    return true;
}

bool Cmd_APHasItem_Execute(COMMAND_ARGS) {
    *result = 0;
    int idx = 0;
    std::string name;
    if (ExtractArgs(EXTRACT_ARGS, &idx) && FindItem(idx, name)) *result = 1;
    return true;
}

bool Cmd_APItemForm_Execute(COMMAND_ARGS) {
    *result = 0;
    int idx = 0;
    std::string name;
    if (!ExtractArgs(EXTRACT_ARGS, &idx) || !FindItem(idx, name)) return true;
    auto it = g_itemMap.find(name);
    if (it == g_itemMap.end()) {
        Log("Sin FormID para: " + name);
        return true;
    }
    TESForm* form = LookupFormByID(it->second.formId);
    if (form) *((UInt32*)result) = form->refID;
    else Log("FormID no encontrado para: " + name);
    return true;
}

bool Cmd_APItemCount_Execute(COMMAND_ARGS) {
    *result = 0;
    int idx = 0;
    std::string name;
    if (!ExtractArgs(EXTRACT_ARGS, &idx) || !FindItem(idx, name)) return true;
    auto it = g_itemMap.find(name);
    if (it != g_itemMap.end()) *result = it->second.count;
    return true;
}

bool Cmd_APSendCheck_Execute(COMMAND_ARGS) {
    *result = 0;
    int n = 0;
    if (!ExtractArgs(EXTRACT_ARGS, &n)) return true;
    Append("CHECK|" + std::to_string(n));
    *result = 1;
    return true;
}

bool Cmd_APSendLevel_Execute(COMMAND_ARGS) {
    *result = 0;
    int n = 0;
    if (!ExtractArgs(EXTRACT_ARGS, &n)) return true;
    Append("LEVEL|" + std::to_string(n));
    *result = 1;
    return true;
}

bool Cmd_APSendGoal_Execute(COMMAND_ARGS) {
    *result = 0;
    Append("GOAL|");
    *result = 1;
    return true;
}

bool Cmd_APCheckRef_Execute(COMMAND_ARGS) {
    *result = 0;
    TESObjectREFR* ref = NULL;
    if (!ExtractArgs(EXTRACT_ARGS, &ref) || !ref) return true;
    auto it = g_containers.find(ref->refID);
    if (it == g_containers.end()) return true;
    std::ofstream f(AP_DIR "events.txt", std::ios::app);
    f << "CHECK|" << it->second << "\n";
    *result = 1;
    return true;
}

DEFINE_COMMAND_PLUGIN(APCheckRef, "Check de contenedor", 0, kParams_OneObjectRef);
DEFINE_COMMAND_PLUGIN(APSeedId, "Identificador del multiworld", 0, NULL);
DEFINE_COMMAND_PLUGIN(APHasItem, "Existe el objeto i", 0, kParams_OneInt);
DEFINE_COMMAND_PLUGIN(APItemForm, "Form del objeto i", 0, kParams_OneInt);
DEFINE_COMMAND_PLUGIN(APItemCount, "Cantidad del objeto i", 0, kParams_OneInt);
DEFINE_COMMAND_PLUGIN(APSendCheck, "Envia un check por numero", 0, kParams_OneInt);
DEFINE_COMMAND_PLUGIN(APSendLevel, "Envia un check de nivel", 0, kParams_OneInt);
DEFINE_COMMAND_PLUGIN(APSendGoal, "Envia el objetivo completado", 0, NULL);

// ---------------- Aviso de conexion en pantalla ----------------
// El cliente reescribe commands.txt al conectarse. Si cambia con el juego
// ya abierto, avisamos una vez. No detecta desconexiones.
static FILETIME g_start;
static bool g_notified = false;
static int g_waited = 0;        // segundos en partida sin datos del cliente

static void OnNVSEMessage(NVSEMessagingInterface::Message* msg) {
    if (g_notified || msg->type != NVSEMessagingInterface::kMessage_MainGameLoop) return;
    static DWORD last = 0;
    DWORD tick = GetTickCount();
    if (tick - last < 1000) return;
    last = tick;
    PlayerCharacter* player = PlayerCharacter::GetSingleton();
    if (!player || !player->parentCell) return;   // todavia en el menu principal
    WIN32_FILE_ATTRIBUTE_DATA info;
    if (!GetFileAttributesExA(AP_DIR "commands.txt", GetFileExInfoStandard, &info) ||
        CompareFileTime(&info.ftLastWriteTime, &g_start) <= 0) {
        if (++g_waited == 5)   // una sola vez, a los 5 segundos
            QueueUIMessage("NO ESTAS CONECTADO", 0, NULL, NULL, 4.0f, false);
        return;
    }
    g_notified = true;
    QueueUIMessage("TE CONECTASTE", 0, NULL, NULL, 4.0f, false);
}

extern "C" {

bool NVSEPlugin_Query(const NVSEInterface* nvse, PluginInfo* info) {
    info->infoVersion = PluginInfo::kInfoVersion;
    info->name = "ArchipelagoFNV";
    info->version = 1;
    if (nvse->nvseVersion < MAKE_NEW_VEGAS_VERSION(6, 0, 0)) return false;
    if (!nvse->isEditor) {
        GetSystemTimeAsFileTime(&g_start);
        if (nvse->runtimeVersion < RUNTIME_VERSION_1_4_0_525) return false;
    }
    return true;
}

bool NVSEPlugin_Load(NVSEInterface* nvse) {
    // 0x2000 es un valor de PRUEBA: solicita un opcode base propio al equipo de NVSE
    // si vas a distribuir el mod.
    nvse->SetOpcodeBase(0x2000);
    nvse->RegisterCommand(&kCommandInfo_APSeedId);
    nvse->RegisterCommand(&kCommandInfo_APHasItem);
    nvse->RegisterTypedCommand(&kCommandInfo_APItemForm, kRetnType_Form);
    nvse->RegisterCommand(&kCommandInfo_APItemCount);
    nvse->RegisterCommand(&kCommandInfo_APSendCheck);
    nvse->RegisterCommand(&kCommandInfo_APSendLevel);
    nvse->RegisterCommand(&kCommandInfo_APSendGoal);
    nvse->RegisterCommand(&kCommandInfo_APCheckRef);
    LoadItemMap();
    LoadContainers();
    if (!nvse->isEditor) {
        NVSEMessagingInterface* messaging =
            static_cast<NVSEMessagingInterface*>(nvse->QueryInterface(kInterface_Messaging));
        if (messaging)
            messaging->RegisterListener(nvse->GetPluginHandle(), "NVSE", OnNVSEMessage);
    }
    Log("ArchipelagoFNV cargado");
    return true;
}

}
