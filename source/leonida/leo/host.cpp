#include <Windows.h>
#include <TlHelp32.h>
#include <Xinput.h>
#include <d3d12.h>
#include <dxgi1_4.h>
#include <wrl/client.h>

#include <MinHook.h>
#include <imgui.h>
#include <imgui_impl_dx12.h>
#include <victory_mod_sdk.h>
#include "leonida_p2.h"

#include <algorithm>
#include <cstdlib>
#include <array>
#include <atomic>
#include <chrono>
#include <filesystem>
#include <memory>
#include <mutex>
#include <utility>
#include <string>
#include <thread>
#include <vector>

using Microsoft::WRL::ComPtr;

namespace {

using PresentFn = HRESULT(STDMETHODCALLTYPE*)(IDXGISwapChain*, UINT, UINT);
using ResizeBuffersFn = HRESULT(STDMETHODCALLTYPE*)(IDXGISwapChain*, UINT, UINT, UINT, DXGI_FORMAT, UINT);
using ExecuteCommandListsFn = void(STDMETHODCALLTYPE*)(ID3D12CommandQueue*, UINT, ID3D12CommandList* const*);
using D3D12CreateDeviceFn = HRESULT(WINAPI*)(IUnknown*, D3D_FEATURE_LEVEL, REFIID, void**);
using CreateDXGIFactory1Fn = HRESULT(WINAPI*)(REFIID, void**);

PresentFn original_present = nullptr;
ResizeBuffersFn original_resize_buffers = nullptr;
ExecuteCommandListsFn original_execute_command_lists = nullptr;
HMODULE host_module = nullptr;

std::mutex queue_mutex;
std::vector<ComPtr<ID3D12CommandQueue>> direct_queues;
std::mutex overlay_mutex;
std::mutex log_mutex;
std::atomic_bool stopping = false;
std::array<uint8_t, 256> current_keys{};
std::array<uint8_t, 256> previous_keys{};

// Controller (added for the Hybrid2 play build): hold R2 + X for half a second to open or close the
// cheat menu (the menu's own F5). While the menu is open the pad drives it (D-pad or left stick:
// arrows, A: Enter, B: close, RB: Shift) and the game is given a pad at rest, through a hook of
// XInputGetState (the layer reads its pads with it); after a close the pad stays at rest for the
// game until every button and trigger is let go, so the chord does not leak into the game.
using XInputGetStateFn = DWORD(WINAPI*)(DWORD, XINPUT_STATE*);
XInputGetStateFn original_xinput_get_state = nullptr;
std::atomic_bool pad_menu_open = false;
std::atomic_bool pad_held_back = false;

// Second player (2026-12-15, leonida_p2.h): while the second-player script has controller 2
// (slot 1), the game is told that slot is empty, or both characters would move with it. The
// script itself reads the pad through XInput's by-number entry, which is not hooked, or asks
// here with user index 0x101.
bool second_player_has_pad() {
    static leonida_p2_shared* block = nullptr;
    static std::atomic_bool tried = false;
    if (!tried.exchange(true)) {
        const HANDLE map = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0,
                                              sizeof(leonida_p2_shared), LEONIDA_P2_MAP_NAME);
        if (map) {
            block = static_cast<leonida_p2_shared*>(MapViewOfFile(map, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(leonida_p2_shared)));
        }
    }
    const leonida_p2_shared* shared = block;
    return shared && shared->magic == LEONIDA_P2_MAGIC && shared->wanted != 0 && shared->state == LEONIDA_P2_ACTIVE;
}

// Co-op input page (2026-12-15): the protocol of 4PlayersCoop (vyksav, GPL-3.0), whose plugin
// expects the layer to (1) publish every controller on a page at a fixed address and (2) show the
// game only the device the plugin routes to player 1. Their layer does that in its GameInput
// module (patches/larp-v1.2.4-coop.patch: coop_input.rs). Our layer reads its pads with
// XInputGetState, which this host already hooks, so the same contract is kept here and the
// layer's exe stays as it is. Keyboard and mouse as a player device are not covered here.
struct CoopPage {
    std::atomic<uint32_t> magic, version, route, sequence, connected;
    struct Pad {
        std::atomic<uint64_t> buttons_and_sticks;
        std::atomic<uint32_t> look;
    } pads[4];
};
static_assert(sizeof(CoopPage) == 88 && offsetof(CoopPage, pads) == 24);

std::filesystem::path host_path();

CoopPage* coop_page() {
    static CoopPage* page = nullptr;
    static std::atomic_bool tried = false;
    if (!tried.exchange(true)) {
        // Only when the co-op plugin is installed beside this host (mods\shvi\plugins\story_probe.asi).
        const std::filesystem::path plugin = host_path().parent_path() / L"shvi" / L"plugins" / L"story_probe.asi";
        std::error_code ignored;
        if (std::filesystem::exists(plugin, ignored)) {
            void* memory = VirtualAlloc(reinterpret_cast<void*>(0x5A52434F0000ull), 4096, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
            if (memory == reinterpret_cast<void*>(0x5A52434F0000ull)) {
                auto* fresh = static_cast<CoopPage*>(memory);
                fresh->version.store(1, std::memory_order_relaxed);
                fresh->magic.store(0x504F4F43, std::memory_order_release);
                page = fresh;
            }
        }
    }
    return page;
}

struct CoopPads {
    XINPUT_STATE state[4]{};
    bool connected[4]{};
    ULONGLONG probe_at[4]{};  // when an empty slot is asked again (asking an empty slot is slow)
    bool enter_held = false;
};
CoopPads coop_pads;
std::mutex coop_mutex;

uint64_t coop_pack(const XINPUT_GAMEPAD& pad, uint32_t* look) {
    static constexpr std::pair<WORD, uint32_t> map[] = {
        {XINPUT_GAMEPAD_START, 0x1},          {XINPUT_GAMEPAD_BACK, 0x2},            {XINPUT_GAMEPAD_A, 0x4},
        {XINPUT_GAMEPAD_B, 0x8},              {XINPUT_GAMEPAD_X, 0x10},              {XINPUT_GAMEPAD_Y, 0x20},
        {XINPUT_GAMEPAD_DPAD_UP, 0x40},       {XINPUT_GAMEPAD_DPAD_DOWN, 0x80},      {XINPUT_GAMEPAD_DPAD_LEFT, 0x100},
        {XINPUT_GAMEPAD_DPAD_RIGHT, 0x200},   {XINPUT_GAMEPAD_LEFT_SHOULDER, 0x400}, {XINPUT_GAMEPAD_RIGHT_SHOULDER, 0x800},
        {XINPUT_GAMEPAD_LEFT_THUMB, 0x1000},  {XINPUT_GAMEPAD_RIGHT_THUMB, 0x2000},
    };
    uint64_t buttons = 0;
    for (const auto& [xinput, host] : map) {
        if (pad.wButtons & xinput) {
            buttons |= host;
        }
    }
    *look = static_cast<uint16_t>(pad.sThumbRX) | (static_cast<uint32_t>(static_cast<uint16_t>(pad.sThumbRY)) << 16);
    return buttons | (static_cast<uint64_t>(pad.bLeftTrigger) << 16) | (static_cast<uint64_t>(pad.bRightTrigger) << 24) |
           (static_cast<uint64_t>(static_cast<uint16_t>(pad.sThumbLX)) << 32) |
           (static_cast<uint64_t>(static_cast<uint16_t>(pad.sThumbLY)) << 48);
}

bool coop_env_is_one(const char* name) {
    char value[4] = {};
    return GetEnvironmentVariableA(name, value, sizeof(value)) == 1 && value[0] == '1';
}

// Reads the real pads and publishes them (called when the layer asks for slot 0, once per poll).
void coop_publish(CoopPage* page) {
    const ULONGLONG now = GetTickCount64();
    bool enter = false;
    for (DWORD slot = 0; slot < 4; ++slot) {
        if (!coop_pads.connected[slot] && now < coop_pads.probe_at[slot]) {
            continue;
        }
        XINPUT_STATE fresh{};
        coop_pads.connected[slot] = original_xinput_get_state(slot, &fresh) == ERROR_SUCCESS;
        coop_pads.state[slot] = coop_pads.connected[slot] ? fresh : XINPUT_STATE{};
        if (!coop_pads.connected[slot]) {
            coop_pads.probe_at[slot] = now + 1000;
        }
    }
    page->sequence.fetch_add(1);
    uint32_t connected = 0;
    for (int slot = 0; slot < 4; ++slot) {
        if (!coop_pads.connected[slot]) {
            continue;
        }
        connected |= 1u << slot;
        uint32_t look = 0;
        const uint64_t packed = coop_pack(coop_pads.state[slot].Gamepad, &look);
        page->pads[slot].buttons_and_sticks.store(packed);
        page->pads[slot].look.store(look);
        enter = enter || (coop_pads.state[slot].Gamepad.wButtons & XINPUT_GAMEPAD_Y) != 0;
    }
    page->connected.store(connected);
    page->sequence.fetch_add(1);
    // The plugin's passenger request: a Y press is its signal, not the game's.
    const bool was = std::exchange(coop_pads.enter_held, enter);
    if (enter && !was && coop_env_is_one("LARP_COOP_PASSENGER_REDIRECT") && !pad_menu_open.load()) {
        SetEnvironmentVariableA("LARP_COOP_PASSENGER_REQUEST", "1");
    }
}

DWORD WINAPI hook_xinput_get_state(DWORD user, XINPUT_STATE* state) {
    if (user == 0x101) {
        return original_xinput_get_state(1, state);
    }
    if (CoopPage* page = user < 4 ? coop_page() : nullptr) {
        std::scoped_lock lock(coop_mutex);
        if (user == 0) {
            coop_publish(page);
        }
        const uint32_t route = page->route.load(std::memory_order_acquire);
        const bool strip_enter = coop_env_is_one("LARP_COOP_PASSENGER_REDIRECT");
        if (route >= 1 && route <= 6) {
            // The game sees one device, on its first slot: the routed controller, or a pad at rest.
            if (user != 0) {
                if (state) {
                    *state = XINPUT_STATE{};
                }
                return ERROR_DEVICE_NOT_CONNECTED;
            }
            XINPUT_STATE shown{};
            if (route >= 3 && coop_pads.connected[route - 3]) {
                shown = coop_pads.state[route - 3];
            }
            if (strip_enter) {
                shown.Gamepad.wButtons &= static_cast<WORD>(~XINPUT_GAMEPAD_Y);
            }
            if (pad_menu_open.load() || pad_held_back.load()) {
                shown.Gamepad = XINPUT_GAMEPAD{};
            }
            if (state) {
                *state = shown;
            }
            return ERROR_SUCCESS;
        }
        if (state && coop_pads.connected[user]) {
            *state = coop_pads.state[user];
            if (strip_enter) {
                state->Gamepad.wButtons &= static_cast<WORD>(~XINPUT_GAMEPAD_Y);
            }
            if (pad_menu_open.load() || pad_held_back.load()) {
                state->Gamepad = XINPUT_GAMEPAD{};
            }
            return ERROR_SUCCESS;
        }
        if (state) {
            *state = XINPUT_STATE{};
        }
        return ERROR_DEVICE_NOT_CONNECTED;
    }
    if (user == 1 && second_player_has_pad()) {
        if (state) {
            *state = XINPUT_STATE{};
        }
        return ERROR_DEVICE_NOT_CONNECTED;
    }
    const DWORD result = original_xinput_get_state(user, state);
    if (result == ERROR_SUCCESS && state && (pad_menu_open.load() || pad_held_back.load())) {
        state->Gamepad = XINPUT_GAMEPAD{};
    }
    return result;
}

bool install_pad_hook() {
    if (!LoadLibraryW(L"xinput1_4.dll")) {
        return false;
    }
    if (MH_CreateHookApi(L"xinput1_4", "XInputGetState", reinterpret_cast<LPVOID>(&hook_xinput_get_state),
                         reinterpret_cast<LPVOID*>(&original_xinput_get_state)) != MH_OK) {
        original_xinput_get_state = nullptr;
        return false;
    }
    return true;
}

struct LoadedMod {
    HMODULE module = nullptr;
    const victory_mod_descriptor* descriptor = nullptr;
    bool enabled = true;
    std::filesystem::path path;
    std::filesystem::file_time_type write_time{};
    std::vector<void*> hooks; // targets installed by this mod, removed on hot reload
};

std::vector<LoadedMod> mods;
// Hooks installed while a mod callback runs are attributed to that mod (callbacks are serialized).
std::vector<void*>* hook_sink = nullptr;

std::filesystem::path host_path() {
    std::wstring path(32768, L'\0');
    const DWORD length = GetModuleFileNameW(host_module, path.data(), static_cast<DWORD>(path.size()));
    path.resize(length);
    return std::filesystem::path(path);
}

// The SDK's folder: beside the host DLL, named like it (%LOCALAPPDATA%\victory\mods\gta6-mod-sdk.dll
// -> %LOCALAPPDATA%\victory\mods\gta6-mod-sdk\). It holds the mod DLLs and the log. VIctory's
// native loader only loads the DLLs at the top of its mods folder, so it loads the host and the
// host loads these.
std::filesystem::path sdk_directory() {
    const std::filesystem::path host = host_path();
    return host.parent_path() / host.stem();
}

void VICTORY_MOD_CALL sdk_log(victory_mod_log_level level, const char* message) {
    const char* label = "INFO";
    if (level == VICTORY_MOD_LOG_WARNING) {
        label = "WARN";
    } else if (level == VICTORY_MOD_LOG_ERROR) {
        label = "ERROR";
    }
    const std::string line = std::string("[") + label + "] " + (message ? message : "") + "\r\n";
    OutputDebugStringA(("[gta6-mod-sdk] " + line).c_str());

    std::scoped_lock lock(log_mutex);
    const std::filesystem::path directory = sdk_directory();
    std::error_code ignored;
    std::filesystem::create_directories(directory, ignored);
    const std::filesystem::path log_path = directory / (host_path().stem().wstring() + L".log");
    HANDLE file = CreateFileW(
        log_path.c_str(),
        FILE_APPEND_DATA,
        FILE_SHARE_READ | FILE_SHARE_WRITE,
        nullptr,
        OPEN_ALWAYS,
        FILE_ATTRIBUTE_NORMAL,
        nullptr);
    if (file != INVALID_HANDLE_VALUE) {
        DWORD written = 0;
        WriteFile(file, line.data(), static_cast<DWORD>(line.size()), &written, nullptr);
        CloseHandle(file);
    }
}

uintptr_t VICTORY_MOD_CALL sdk_title_base() {
    const HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE | TH32CS_SNAPMODULE32, GetCurrentProcessId());
    if (snapshot == INVALID_HANDLE_VALUE) {
        return 0;
    }
    MODULEENTRY32W entry{};
    entry.dwSize = sizeof(entry);
    uintptr_t result = 0;
    DWORD result_size = 0;
    // VIctory names the title's image victory-image-<hash>.dll; larp (the Hybrid2 builds) names it
    // larp-image-<hash>.dll and loads the title's DLLs under the same prefix: the title is the
    // largest of them (its executable image).
    if (Module32FirstW(snapshot, &entry)) {
        do {
            const std::wstring name = entry.szModule;
            const bool image = (name.starts_with(L"victory-image-") || name.starts_with(L"larp-image-")) &&
                               name.ends_with(L".dll");
            if (image && entry.modBaseSize > result_size) {
                result = reinterpret_cast<uintptr_t>(entry.modBaseAddr);
                result_size = entry.modBaseSize;
            }
        } while (Module32NextW(snapshot, &entry));
    }
    CloseHandle(snapshot);
    return result;
}

size_t image_size(uintptr_t base) {
    if (!base) {
        return 0;
    }
    __try {
        const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
        if (dos->e_magic != IMAGE_DOS_SIGNATURE) {
            return 0;
        }
        const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
        if (nt->Signature != IMAGE_NT_SIGNATURE || nt->OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC) {
            return 0;
        }
        return nt->OptionalHeader.SizeOfImage;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

size_t VICTORY_MOD_CALL sdk_title_size() {
    return image_size(sdk_title_base());
}

bool readable_protection(DWORD protection) {
    if ((protection & PAGE_GUARD) || (protection & PAGE_NOACCESS)) {
        return false;
    }
    const DWORD access = protection & 0xff;
    return access == PAGE_READONLY || access == PAGE_READWRITE || access == PAGE_WRITECOPY ||
        access == PAGE_EXECUTE_READ || access == PAGE_EXECUTE_READWRITE || access == PAGE_EXECUTE_WRITECOPY;
}

bool writable_protection(DWORD protection) {
    if ((protection & PAGE_GUARD) || (protection & PAGE_NOACCESS)) {
        return false;
    }
    const DWORD access = protection & 0xff;
    return access == PAGE_READWRITE || access == PAGE_WRITECOPY ||
        access == PAGE_EXECUTE_READWRITE || access == PAGE_EXECUTE_WRITECOPY;
}

bool range_has_protection(uintptr_t address, size_t size, bool (*accepts)(DWORD)) {
    if (!address || !size || size > UINTPTR_MAX - address) {
        return false;
    }

    const uintptr_t end = address + size;
    uintptr_t cursor = address;
    while (cursor < end) {
        MEMORY_BASIC_INFORMATION region{};
        if (!VirtualQuery(reinterpret_cast<const void*>(cursor), &region, sizeof(region)) || region.State != MEM_COMMIT ||
            !accepts(region.Protect)) {
            return false;
        }
        const uintptr_t region_end = reinterpret_cast<uintptr_t>(region.BaseAddress) + region.RegionSize;
        if (region_end <= cursor) {
            return false;
        }
        cursor = std::min(end, region_end);
    }
    return true;
}

int VICTORY_MOD_CALL sdk_read_memory(uintptr_t address, void* output, size_t size) {
    if (!output || !range_has_protection(address, size, readable_protection)) {
        return 0;
    }
    __try {
        memcpy(output, reinterpret_cast<const void*>(address), size);
        return 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

int VICTORY_MOD_CALL sdk_write_memory(uintptr_t address, const void* data, size_t size) {
    if (!data || !range_has_protection(address, size, writable_protection)) {
        return 0;
    }
    __try {
        memcpy(reinterpret_cast<void*>(address), data, size);
        return 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

uintptr_t VICTORY_MOD_CALL sdk_scan_title(const uint8_t* pattern, const char* mask) {
    if (!pattern || !mask || !*mask) {
        return 0;
    }
    const uintptr_t base = sdk_title_base();
    const size_t size = image_size(base);
    const size_t pattern_size = strlen(mask);
    if (!base || pattern_size > size) {
        return 0;
    }

    const uintptr_t end = base + size;
    uintptr_t cursor = base;
    while (cursor < end) {
        MEMORY_BASIC_INFORMATION region{};
        if (!VirtualQuery(reinterpret_cast<const void*>(cursor), &region, sizeof(region))) {
            break;
        }
        const uintptr_t region_start = std::max(cursor, reinterpret_cast<uintptr_t>(region.BaseAddress));
        const uintptr_t region_end = std::min(end, reinterpret_cast<uintptr_t>(region.BaseAddress) + region.RegionSize);
        if (region.State == MEM_COMMIT && readable_protection(region.Protect) && region_end - region_start >= pattern_size) {
            const auto* bytes = reinterpret_cast<const uint8_t*>(region_start);
            const size_t available = region_end - region_start;
            for (size_t i = 0; i <= available - pattern_size; ++i) {
                bool found = true;
                for (size_t j = 0; j < pattern_size; ++j) {
                    if (mask[j] == 'x' && bytes[i + j] != pattern[j]) {
                        found = false;
                        break;
                    }
                }
                if (found) {
                    return region_start + i;
                }
            }
        }
        cursor = region_end > cursor ? region_end : cursor + 0x1000;
    }
    return 0;
}

int VICTORY_MOD_CALL sdk_install_hook(void* target, void* detour, void** original) {
    if (!target || !detour || !original) {
        return 0;
    }
    const MH_STATUS created = MH_CreateHook(target, detour, original);
    if (created != MH_OK) {
        return 0;
    }
    if (MH_EnableHook(target) != MH_OK) {
        MH_RemoveHook(target);
        return 0;
    }
    if (hook_sink) {
        hook_sink->push_back(target);
    }
    return 1;
}

const victory_mod_host_api host_api = {
    sizeof(victory_mod_host_api),
    VICTORY_MOD_SDK_ABI_VERSION,
    sdk_log,
    sdk_title_base,
    sdk_title_size,
    sdk_scan_title,
    sdk_install_hook,
    sdk_read_memory,
    sdk_write_memory,
};

const victory_mod_descriptor* safe_query(victory_mod_query_fn query) {
    __try {
        return query();
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

bool safe_on_load(void(VICTORY_MOD_CALL* callback)(const victory_mod_host_api*)) {
    __try {
        callback(&host_api);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool safe_on_frame(void(VICTORY_MOD_CALL* callback)(const victory_mod_frame*), const victory_mod_frame* frame) {
    __try {
        callback(frame);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

std::vector<std::filesystem::path> mod_paths() {
    const std::filesystem::path directory = sdk_directory();
    std::error_code error;
    std::vector<std::filesystem::path> paths;
    if (!std::filesystem::is_directory(directory, error)) {
        return paths;
    }
    for (const auto& entry : std::filesystem::directory_iterator(directory, error)) {
        if (!error && entry.is_regular_file() && entry.path().extension() == L".dll") {
            paths.push_back(entry.path());
        }
    }
    std::ranges::sort(paths);
    return paths;
}

bool load_mod(const std::filesystem::path& path, LoadedMod* out) {
    HMODULE module = LoadLibraryExW(
        path.c_str(),
        nullptr,
        LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!module) {
        sdk_log(VICTORY_MOD_LOG_ERROR, ("Could not load mod: " + path.filename().string()).c_str());
        return false;
    }
    const auto query = reinterpret_cast<victory_mod_query_fn>(GetProcAddress(module, "victory_mod_query"));
    const victory_mod_descriptor* descriptor = query ? safe_query(query) : nullptr;
    if (!descriptor || descriptor->struct_size < sizeof(victory_mod_descriptor) ||
        descriptor->abi_version != VICTORY_MOD_SDK_ABI_VERSION || !descriptor->name) {
        sdk_log(VICTORY_MOD_LOG_ERROR, ("Invalid mod ABI: " + path.filename().string()).c_str());
        FreeLibrary(module);
        return false;
    }

    LoadedMod mod;
    mod.module = module;
    mod.descriptor = descriptor;
    mod.path = path;
    std::error_code error;
    mod.write_time = std::filesystem::last_write_time(path, error);
    hook_sink = &mod.hooks;
    const bool loaded = !descriptor->on_load || safe_on_load(descriptor->on_load);
    hook_sink = nullptr;
    if (!loaded) {
        mod.enabled = false;
        sdk_log(VICTORY_MOD_LOG_ERROR, (std::string("Mod crashed in on_load: ") + descriptor->name).c_str());
    } else {
        const std::string version = descriptor->version ? descriptor->version : "unknown";
        sdk_log(VICTORY_MOD_LOG_INFO, (std::string("Loaded mod: ") + descriptor->name + " " + version).c_str());
    }
    *out = std::move(mod);
    return true;
}

void load_mods() {
    const auto paths = mod_paths();
    if (paths.empty()) {
        sdk_log(VICTORY_MOD_LOG_WARNING, "No mods found");
        return;
    }
    for (const auto& path : paths) {
        LoadedMod mod;
        if (load_mod(path, &mod)) {
            mods.push_back(std::move(mod));
        }
    }
}

bool safe_on_unload(void(VICTORY_MOD_CALL* callback)()) {
    __try {
        callback();
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// F9: unload every mod whose DLL changed on disk (rebuilt, or renamed aside and replaced), then
// load it again; new DLLs in the mods folder are loaded too. Unchanged mods (including the Go
// runtime mod, which cannot be unloaded) are left alone. Runs on the render thread with
// overlay_mutex held, so no on_frame call is in progress.
void reload_changed_mods() {
    sdk_log(VICTORY_MOD_LOG_INFO, "Hot reload requested");
    size_t reloaded = 0;
    for (auto& mod : mods) {
        std::error_code error;
        const auto now = std::filesystem::last_write_time(mod.path, error);
        if (error || now == mod.write_time) {
            continue;
        }
        const std::string name = mod.descriptor && mod.descriptor->name ? mod.descriptor->name : "?";
        if (mod.descriptor && mod.descriptor->on_unload) {
            safe_on_unload(mod.descriptor->on_unload);
        }
        for (void* target : mod.hooks) {
            MH_DisableHook(target);
            MH_RemoveHook(target);
        }
        // Let title threads that were inside the mod's detours return before its code goes away.
        std::this_thread::sleep_for(std::chrono::milliseconds(300));
        FreeLibrary(mod.module);
        LoadedMod fresh;
        if (load_mod(mod.path, &fresh)) {
            mod = std::move(fresh);
            ++reloaded;
        } else {
            mod.module = nullptr;
            mod.descriptor = nullptr;
            mod.enabled = false;
            mod.hooks.clear();
            sdk_log(VICTORY_MOD_LOG_ERROR, ("Hot reload failed for " + name).c_str());
        }
    }
    for (const auto& path : mod_paths()) {
        const bool known = std::ranges::any_of(mods, [&](const LoadedMod& m) { return m.path == path; });
        LoadedMod mod;
        if (!known && load_mod(path, &mod)) {
            mods.push_back(std::move(mod));
            ++reloaded;
        }
    }
    sdk_log(VICTORY_MOD_LOG_INFO, ("Hot reload done: " + std::to_string(reloaded) + " mod(s) (re)loaded").c_str());
}

void VICTORY_MOD_CALL frame_draw_text(float x, float y, float size, uint32_t color, const char* text) {
    if (!text || !ImGui::GetCurrentContext()) {
        return;
    }
    const ImU32 imgui_color = IM_COL32(
        (color >> 24) & 0xff,
        (color >> 16) & 0xff,
        (color >> 8) & 0xff,
        color & 0xff);
    ImGui::GetForegroundDrawList()->AddText(ImGui::GetFont(), size, ImVec2(x, y), imgui_color, text);
}

void VICTORY_MOD_CALL frame_draw_rect(float x, float y, float width, float height, uint32_t color) {
    if (!ImGui::GetCurrentContext() || width <= 0.0f || height <= 0.0f) {
        return;
    }
    const ImU32 imgui_color = IM_COL32(
        (color >> 24) & 0xff,
        (color >> 16) & 0xff,
        (color >> 8) & 0xff,
        color & 0xff);
    ImGui::GetForegroundDrawList()->AddRectFilled(ImVec2(x, y), ImVec2(x + width, y + height), imgui_color);
}

void VICTORY_MOD_CALL frame_draw_round_rect(float x, float y, float width, float height, float radius, uint32_t color) {
    if (!ImGui::GetCurrentContext() || width <= 0.0f || height <= 0.0f) {
        return;
    }
    const ImU32 imgui_color = IM_COL32(
        (color >> 24) & 0xff,
        (color >> 16) & 0xff,
        (color >> 8) & 0xff,
        color & 0xff);
    const float most = (width < height ? width : height) * 0.5f;
    const float rounding = radius < 0.0f ? 0.0f : (radius > most ? most : radius);
    ImGui::GetForegroundDrawList()->AddRectFilled(ImVec2(x, y), ImVec2(x + width, y + height), imgui_color, rounding);
}

void VICTORY_MOD_CALL frame_draw_circle(float center_x, float center_y, float radius, uint32_t color) {
    if (!ImGui::GetCurrentContext() || radius <= 0.0f) {
        return;
    }
    const ImU32 imgui_color = IM_COL32(
        (color >> 24) & 0xff,
        (color >> 16) & 0xff,
        (color >> 8) & 0xff,
        color & 0xff);
    ImGui::GetForegroundDrawList()->AddCircleFilled(ImVec2(center_x, center_y), radius, imgui_color, 0);
}

void VICTORY_MOD_CALL frame_measure_text(float size, const char* text, float* width, float* height) {
    if (width) {
        *width = 0.0f;
    }
    if (height) {
        *height = 0.0f;
    }
    if (!text || !ImGui::GetCurrentContext()) {
        return;
    }
    ImFont* font = ImGui::GetFont();
    const ImVec2 base = ImGui::CalcTextSize(text);
    const float scale = size / font->FontSize;
    if (width) {
        *width = base.x * scale;
    }
    if (height) {
        *height = base.y * scale;
    }
}

int VICTORY_MOD_CALL frame_key_down(uint32_t virtual_key) {
    return virtual_key < current_keys.size() && current_keys[virtual_key] ? 1 : 0;
}

int VICTORY_MOD_CALL frame_key_pressed(uint32_t virtual_key) {
    return virtual_key < current_keys.size() && current_keys[virtual_key] && !previous_keys[virtual_key] ? 1 : 0;
}

void poll_pad() {
    using clock = std::chrono::steady_clock;
    static clock::time_point chord_since{};
    static bool chord_fired = false;
    static WORD last_buttons = 0;
    if (!original_xinput_get_state) {
        return;
    }
    WORD buttons = 0;
    BYTE right_trigger = 0;
    BYTE left_trigger = 0;
    SHORT stick_x = 0;
    SHORT stick_y = 0;
    for (DWORD user = 0; user < XUSER_MAX_COUNT; ++user) {
        XINPUT_STATE state{};
        if (original_xinput_get_state(user, &state) != ERROR_SUCCESS) {
            continue;
        }
        const XINPUT_GAMEPAD& pad = state.Gamepad;
        buttons |= pad.wButtons;
        right_trigger = (std::max)(right_trigger, pad.bRightTrigger);
        left_trigger = (std::max)(left_trigger, pad.bLeftTrigger);
        if (std::abs(pad.sThumbLX) > std::abs(stick_x)) {
            stick_x = pad.sThumbLX;
        }
        if (std::abs(pad.sThumbLY) > std::abs(stick_y)) {
            stick_y = pad.sThumbLY;
        }
    }
    const WORD pressed = buttons & static_cast<WORD>(~last_buttons);
    last_buttons = buttons;
    const auto toggle = [] {
        current_keys[VK_F5] = 1; // the menu's own toggle, as a press this frame
        pad_menu_open = !pad_menu_open.load();
        if (!pad_menu_open) {
            pad_held_back = true;
        }
    };
    const clock::time_point now = clock::now();
    const bool chord = right_trigger > XINPUT_GAMEPAD_TRIGGER_THRESHOLD * 4 && (buttons & XINPUT_GAMEPAD_X) != 0;
    if (chord) {
        if (chord_since == clock::time_point{}) {
            chord_since = now;
        }
        if (!chord_fired && now - chord_since >= std::chrono::milliseconds(500)) {
            chord_fired = true;
            toggle();
        }
    } else {
        chord_since = clock::time_point{};
        chord_fired = false;
    }
    if (pad_menu_open && !chord_fired) {
        constexpr SHORT tilt = 16000;
        current_keys[VK_UP] |= (buttons & XINPUT_GAMEPAD_DPAD_UP) != 0 || stick_y > tilt;
        current_keys[VK_DOWN] |= (buttons & XINPUT_GAMEPAD_DPAD_DOWN) != 0 || stick_y < -tilt;
        current_keys[VK_LEFT] |= (buttons & XINPUT_GAMEPAD_DPAD_LEFT) != 0 || stick_x < -tilt;
        current_keys[VK_RIGHT] |= (buttons & XINPUT_GAMEPAD_DPAD_RIGHT) != 0 || stick_x > tilt;
        current_keys[VK_RETURN] |= (buttons & XINPUT_GAMEPAD_A) != 0;
        // 2026-12-15 (Leonida Unleashed menu): LB / RB change the tab (Page Up / Page Down); the big
        // step (Shift) moved from RB to the left trigger.
        current_keys[VK_PRIOR] |= (buttons & XINPUT_GAMEPAD_LEFT_SHOULDER) != 0;
        current_keys[VK_NEXT] |= (buttons & XINPUT_GAMEPAD_RIGHT_SHOULDER) != 0;
        current_keys[VK_SHIFT] |= left_trigger > XINPUT_GAMEPAD_TRIGGER_THRESHOLD * 4;
        if (pressed & XINPUT_GAMEPAD_B) {
            toggle();
        }
    }
    // Held back after a close until the pad is at rest.
    if (pad_held_back && buttons == 0 && right_trigger < XINPUT_GAMEPAD_TRIGGER_THRESHOLD &&
        left_trigger < XINPUT_GAMEPAD_TRIGGER_THRESHOLD) {
        pad_held_back = false;
    }
}

void poll_keys() {
    previous_keys = current_keys;
    for (size_t key = 0; key < current_keys.size(); ++key) {
        current_keys[key] = (GetAsyncKeyState(static_cast<int>(key)) & 0x8000) != 0;
    }
    // The keyboard's own F5 opens and closes the menu too: the pad follows it.
    if (current_keys[VK_F5] && !previous_keys[VK_F5]) {
        pad_menu_open = !pad_menu_open.load();
    }
    poll_pad();
}

struct FrameResources {
    ComPtr<ID3D12CommandAllocator> allocator;
    ComPtr<ID3D12Resource> back_buffer;
    D3D12_CPU_DESCRIPTOR_HANDLE rtv{};
    UINT64 fence_value = 0;
};

class Overlay {
public:
    bool initialize(IDXGISwapChain* swap_chain, ID3D12CommandQueue* queue) {
        DXGI_SWAP_CHAIN_DESC desc{};
        if (FAILED(swap_chain->GetDesc(&desc)) || desc.BufferCount == 0 ||
            FAILED(swap_chain->GetDevice(IID_PPV_ARGS(&device_)))) {
            return false;
        }
        queue_ = queue;
        swap_chain->QueryInterface(IID_PPV_ARGS(&swap_chain_));
        if (!swap_chain_) {
            return false;
        }

        format_ = desc.BufferDesc.Format;
        width_ = desc.BufferDesc.Width;
        height_ = desc.BufferDesc.Height;

        D3D12_DESCRIPTOR_HEAP_DESC rtv_desc{};
        rtv_desc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
        rtv_desc.NumDescriptors = desc.BufferCount;
        if (FAILED(device_->CreateDescriptorHeap(&rtv_desc, IID_PPV_ARGS(&rtv_heap_)))) {
            return false;
        }
        D3D12_DESCRIPTOR_HEAP_DESC srv_desc{};
        srv_desc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
        srv_desc.NumDescriptors = 1;
        srv_desc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
        if (FAILED(device_->CreateDescriptorHeap(&srv_desc, IID_PPV_ARGS(&srv_heap_)))) {
            return false;
        }

        const UINT rtv_step = device_->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
        D3D12_CPU_DESCRIPTOR_HANDLE rtv = rtv_heap_->GetCPUDescriptorHandleForHeapStart();
        frames_.resize(desc.BufferCount);
        for (UINT i = 0; i < desc.BufferCount; ++i) {
            auto& frame = frames_[i];
            if (FAILED(device_->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&frame.allocator))) ||
                FAILED(swap_chain_->GetBuffer(i, IID_PPV_ARGS(&frame.back_buffer)))) {
                return false;
            }
            frame.rtv = rtv;
            device_->CreateRenderTargetView(frame.back_buffer.Get(), nullptr, frame.rtv);
            rtv.ptr += rtv_step;
        }

        if (FAILED(device_->CreateCommandList(
                0,
                D3D12_COMMAND_LIST_TYPE_DIRECT,
                frames_[0].allocator.Get(),
                nullptr,
                IID_PPV_ARGS(&command_list_))) ||
            FAILED(command_list_->Close()) ||
            FAILED(device_->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence_)))) {
            return false;
        }
        fence_event_ = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        if (!fence_event_) {
            return false;
        }

        IMGUI_CHECKVERSION();
        ImGui::CreateContext();
        ImGui::StyleColorsDark();
        ImGuiIO& io = ImGui::GetIO();
        io.IniFilename = nullptr;
        io.LogFilename = nullptr;

        ImGui_ImplDX12_InitInfo info{};
        info.Device = device_.Get();
        info.CommandQueue = queue_.Get();
        info.NumFramesInFlight = static_cast<int>(frames_.size());
        info.RTVFormat = format_;
        info.DSVFormat = DXGI_FORMAT_UNKNOWN;
        info.SrvDescriptorHeap = srv_heap_.Get();
        info.LegacySingleSrvCpuDescriptor = srv_heap_->GetCPUDescriptorHandleForHeapStart();
        info.LegacySingleSrvGpuDescriptor = srv_heap_->GetGPUDescriptorHandleForHeapStart();
        if (!ImGui_ImplDX12_Init(&info)) {
            ImGui::DestroyContext();
            return false;
        }

        last_frame_ = std::chrono::steady_clock::now();
        initialized_ = true;
        sdk_log(VICTORY_MOD_LOG_INFO, "Overlay initialized");
        return true;
    }

    ~Overlay() {
        wait_for_all_frames();
        if (initialized_) {
            ImGui_ImplDX12_Shutdown();
            ImGui::DestroyContext();
        }
        if (fence_event_) {
            CloseHandle(fence_event_);
        }
    }

    bool matches(IDXGISwapChain* swap_chain) const {
        ComPtr<IDXGISwapChain3> candidate;
        swap_chain->QueryInterface(IID_PPV_ARGS(&candidate));
        return candidate.Get() == swap_chain_.Get();
    }

    bool render() {
        if (!initialized_) {
            return false;
        }
        const UINT index = swap_chain_->GetCurrentBackBufferIndex();
        if (index >= frames_.size()) {
            return false;
        }
        auto& resources = frames_[index];
        if (!wait_for_frame(resources) || FAILED(resources.allocator->Reset()) ||
            FAILED(command_list_->Reset(resources.allocator.Get(), nullptr))) {
            return false;
        }

        DXGI_SWAP_CHAIN_DESC desc{};
        if (SUCCEEDED(swap_chain_->GetDesc(&desc))) {
            width_ = desc.BufferDesc.Width;
            height_ = desc.BufferDesc.Height;
        }
        if (width_ == 0 || height_ == 0) {
            command_list_->Close();
            return true;
        }

        const auto now = std::chrono::steady_clock::now();
        const float delta = std::clamp(
            std::chrono::duration<float>(now - last_frame_).count(),
            1.0f / 240.0f,
            0.1f);
        last_frame_ = now;

        ImGuiIO& io = ImGui::GetIO();
        io.DisplaySize = ImVec2(static_cast<float>(width_), static_cast<float>(height_));
        io.DeltaTime = delta;
        ImGui_ImplDX12_NewFrame();
        ImGui::NewFrame();
        poll_keys();

        const victory_mod_frame frame = {
            sizeof(victory_mod_frame),
            width_,
            height_,
            delta,
            frame_draw_text,
            frame_measure_text,
            frame_key_down,
            frame_key_pressed,
            frame_draw_rect,
            frame_draw_round_rect,
            frame_draw_circle,
        };
        if (frame_key_pressed(VK_F9)) {
            reload_changed_mods();
        }
        for (auto& mod : mods) {
            if (!mod.enabled || !mod.descriptor || !mod.descriptor->on_frame) {
                continue;
            }
            hook_sink = &mod.hooks;
            const bool ok = safe_on_frame(mod.descriptor->on_frame, &frame);
            hook_sink = nullptr;
            if (!ok) {
                mod.enabled = false;
                sdk_log(VICTORY_MOD_LOG_ERROR, (std::string("Disabled mod after on_frame crash: ") + mod.descriptor->name).c_str());
            }
        }
        ImGui::Render();

        D3D12_RESOURCE_BARRIER barrier{};
        barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        barrier.Transition.pResource = resources.back_buffer.Get();
        barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
        barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_PRESENT;
        barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_RENDER_TARGET;
        command_list_->ResourceBarrier(1, &barrier);
        command_list_->OMSetRenderTargets(1, &resources.rtv, FALSE, nullptr);
        ID3D12DescriptorHeap* heaps[] = {srv_heap_.Get()};
        command_list_->SetDescriptorHeaps(1, heaps);
        ImGui_ImplDX12_RenderDrawData(ImGui::GetDrawData(), command_list_.Get());
        std::swap(barrier.Transition.StateBefore, barrier.Transition.StateAfter);
        command_list_->ResourceBarrier(1, &barrier);

        if (FAILED(command_list_->Close())) {
            return false;
        }
        ID3D12CommandList* lists[] = {command_list_.Get()};
        original_execute_command_lists(queue_.Get(), 1, lists);
        resources.fence_value = ++next_fence_value_;
        return SUCCEEDED(queue_->Signal(fence_.Get(), resources.fence_value));
    }

private:
    bool wait_for_frame(const FrameResources& frame) const {
        if (!fence_ || frame.fence_value == 0 || fence_->GetCompletedValue() >= frame.fence_value) {
            return true;
        }
        return SUCCEEDED(fence_->SetEventOnCompletion(frame.fence_value, fence_event_)) &&
            WaitForSingleObject(fence_event_, 2000) == WAIT_OBJECT_0;
    }

    void wait_for_all_frames() const {
        for (const auto& frame : frames_) {
            wait_for_frame(frame);
        }
    }

    bool initialized_ = false;
    UINT width_ = 0;
    UINT height_ = 0;
    DXGI_FORMAT format_ = DXGI_FORMAT_UNKNOWN;
    UINT64 next_fence_value_ = 0;
    HANDLE fence_event_ = nullptr;
    std::chrono::steady_clock::time_point last_frame_{};
    ComPtr<ID3D12Device> device_;
    ComPtr<ID3D12CommandQueue> queue_;
    ComPtr<IDXGISwapChain3> swap_chain_;
    ComPtr<ID3D12DescriptorHeap> rtv_heap_;
    ComPtr<ID3D12DescriptorHeap> srv_heap_;
    ComPtr<ID3D12GraphicsCommandList> command_list_;
    ComPtr<ID3D12Fence> fence_;
    std::vector<FrameResources> frames_;
};

std::unique_ptr<Overlay> overlay;

ComPtr<ID3D12CommandQueue> queue_for(IDXGISwapChain* swap_chain) {
    ComPtr<ID3D12Device> swap_device;
    ComPtr<IUnknown> swap_identity;
    if (FAILED(swap_chain->GetDevice(IID_PPV_ARGS(&swap_device))) || FAILED(swap_device.As(&swap_identity))) {
        return nullptr;
    }
    std::scoped_lock lock(queue_mutex);
    for (const auto& queue : direct_queues) {
        ComPtr<ID3D12Device> queue_device;
        ComPtr<IUnknown> queue_identity;
        if (SUCCEEDED(queue->GetDevice(IID_PPV_ARGS(&queue_device))) &&
            SUCCEEDED(queue_device.As(&queue_identity)) && queue_identity.Get() == swap_identity.Get()) {
            return queue;
        }
    }
    return nullptr;
}

void STDMETHODCALLTYPE hook_execute_command_lists(
    ID3D12CommandQueue* queue,
    UINT count,
    ID3D12CommandList* const* lists) {
    if (queue->GetDesc().Type == D3D12_COMMAND_LIST_TYPE_DIRECT) {
        std::scoped_lock lock(queue_mutex);
        const bool known = std::ranges::any_of(direct_queues, [queue](const auto& item) {
            return item.Get() == queue;
        });
        if (!known) {
            direct_queues.emplace_back(queue);
        }
    }
    original_execute_command_lists(queue, count, lists);
}

HRESULT STDMETHODCALLTYPE hook_present(IDXGISwapChain* swap_chain, UINT sync_interval, UINT flags) {
    {
        std::scoped_lock lock(overlay_mutex);
        if (overlay && !overlay->matches(swap_chain)) {
            overlay.reset();
        }
        if (!overlay) {
            if (auto queue = queue_for(swap_chain)) {
                auto candidate = std::make_unique<Overlay>();
                if (candidate->initialize(swap_chain, queue.Get())) {
                    overlay = std::move(candidate);
                }
            }
        }
        if (overlay && !overlay->render()) {
            sdk_log(VICTORY_MOD_LOG_ERROR, "Overlay rendering failed");
            overlay.reset();
        }
    }
    return original_present(swap_chain, sync_interval, flags);
}

HRESULT STDMETHODCALLTYPE hook_resize_buffers(
    IDXGISwapChain* swap_chain,
    UINT buffer_count,
    UINT width,
    UINT height,
    DXGI_FORMAT format,
    UINT flags) {
    {
        std::scoped_lock lock(overlay_mutex);
        if (overlay && overlay->matches(swap_chain)) {
            overlay.reset();
        }
    }
    return original_resize_buffers(swap_chain, buffer_count, width, height, format, flags);
}

bool install_render_hooks() {
    HMODULE d3d12 = nullptr;
    HMODULE dxgi = nullptr;
    while (!stopping && (!(d3d12 = GetModuleHandleW(L"d3d12.dll")) || !(dxgi = GetModuleHandleW(L"dxgi.dll")))) {
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
    if (stopping) {
        return false;
    }

    const auto create_device = reinterpret_cast<D3D12CreateDeviceFn>(GetProcAddress(d3d12, "D3D12CreateDevice"));
    const auto create_factory = reinterpret_cast<CreateDXGIFactory1Fn>(GetProcAddress(dxgi, "CreateDXGIFactory1"));
    if (!create_device || !create_factory) {
        return false;
    }

    ComPtr<ID3D12Device> device;
    ComPtr<IDXGIFactory2> factory;
    ComPtr<ID3D12CommandQueue> queue;
    if (FAILED(create_device(nullptr, D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&device))) ||
        FAILED(create_factory(IID_PPV_ARGS(&factory)))) {
        return false;
    }
    D3D12_COMMAND_QUEUE_DESC queue_desc{};
    queue_desc.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
    if (FAILED(device->CreateCommandQueue(&queue_desc, IID_PPV_ARGS(&queue)))) {
        return false;
    }

    HWND window = CreateWindowExW(0, L"STATIC", L"VictoryModSDKHook", WS_OVERLAPPED, 0, 0, 8, 8, nullptr, nullptr, nullptr, nullptr);
    if (!window) {
        return false;
    }
    DXGI_SWAP_CHAIN_DESC1 swap_desc{};
    swap_desc.Width = 8;
    swap_desc.Height = 8;
    swap_desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    swap_desc.SampleDesc.Count = 1;
    swap_desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    swap_desc.BufferCount = 2;
    swap_desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    ComPtr<IDXGISwapChain1> swap_chain;
    const HRESULT swap_result = factory->CreateSwapChainForHwnd(queue.Get(), window, &swap_desc, nullptr, nullptr, &swap_chain);
    DestroyWindow(window);
    if (FAILED(swap_result)) {
        return false;
    }

    void** swap_vtable = *reinterpret_cast<void***>(swap_chain.Get());
    void** queue_vtable = *reinterpret_cast<void***>(queue.Get());
    const MH_STATUS initialized = MH_Initialize();
    if (initialized != MH_OK && initialized != MH_ERROR_ALREADY_INITIALIZED) {
        return false;
    }
    if (MH_CreateHook(swap_vtable[8], &hook_present, reinterpret_cast<void**>(&original_present)) != MH_OK ||
        MH_CreateHook(swap_vtable[13], &hook_resize_buffers, reinterpret_cast<void**>(&original_resize_buffers)) != MH_OK ||
        MH_CreateHook(queue_vtable[10], &hook_execute_command_lists, reinterpret_cast<void**>(&original_execute_command_lists)) != MH_OK ||
        MH_EnableHook(MH_ALL_HOOKS) != MH_OK) {
        return false;
    }
    if (install_pad_hook() && MH_EnableHook(MH_ALL_HOOKS) == MH_OK) {
        sdk_log(VICTORY_MOD_LOG_INFO, "Controller: hold R2 + X to open or close the cheat menu");
    } else {
        sdk_log(VICTORY_MOD_LOG_WARNING, "Controller hook not installed: the cheat menu opens with F5 only");
    }
    return true;
}

DWORD WINAPI start(LPVOID) {
    sdk_log(VICTORY_MOD_LOG_INFO, "Victory Mod SDK host starting");
    if (!install_render_hooks()) {
        sdk_log(VICTORY_MOD_LOG_ERROR, "Could not install D3D12/DXGI hooks");
        return 1;
    }
    load_mods();
    sdk_log(VICTORY_MOD_LOG_INFO, "Victory Mod SDK host ready");
    return 0;
}

} // namespace

BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        host_module = instance;
        DisableThreadLibraryCalls(instance);
        if (HANDLE thread = CreateThread(nullptr, 0, start, nullptr, 0, nullptr)) {
            CloseHandle(thread);
        }
    } else if (reason == DLL_PROCESS_DETACH) {
        stopping = true;
    }
    return TRUE;
}
