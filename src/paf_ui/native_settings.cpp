/* GPL-3.0-only. Firmware settings, loaded once without blocking UI events. */
#include "paf_ui/native_settings.h"
#include "paf_ui/runtime.h"
extern "C" {
#include "ui/strings.h"
}
#include <app_settings.h>
#include <psp2/sysmodule.h>
#include <psp2/apputil.h>
#include <psp2/kernel/modulemgr.h>
#include <psp2/kernel/processmgr.h>
#include <stdint.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace {
sce::AppSettings *settings;
paf::Plugin *settings_plugin;
paf::Module *sony_libc, *settings_module;
int failure_reason = -1;  // VtStringId; -1 = none
const char *failure_text() { return vt_str(static_cast<VtStringId>(failure_reason)); }
bool failure_reported;
paf::wstring *strings;
constexpr unsigned max_choices = 16;
constexpr unsigned max_preference_rows = 5;
constexpr unsigned list_string_base = max_choices + 2;
constexpr unsigned about_title_string = list_string_base + max_preference_rows * (max_choices + 1);
constexpr unsigned about_body_string = about_title_string + 1;
int commands[max_choices];
unsigned choice_count;
unsigned preference_sizes[max_preference_rows], preference_count;
struct ListState {
    unsigned count;
    int selection, pending_command;
    int commands[max_choices];
};
ListState lists[max_preference_rows];
unsigned list_count;
bool active, finished, closing, pending_open, has_description, has_about;
unsigned version_taps, unlock_taps;
int unlock_command;
int selected_command;
VtSettingsClosed on_closed, on_changed;
sce::AppSettings::InterfaceCallbacks callbacks;
enum { NotStarted, Loading, Loaded, Ready, Failed };
int plugin_state;
void set_state(int value) { __atomic_store_n(&plugin_state, value, __ATOMIC_RELEASE); }
// The firmware can hide a row, but its side panel enumerates every child of
// a <list>. Build exact-size lists once, then show only the relevant row.
char settings_xml[24 * 1024];
size_t xml_size;
bool append_xml(const char *format, ...) {
    va_list args;
    va_start(args, format);
    const size_t space = sizeof settings_xml - xml_size;
    const int size = vsnprintf(settings_xml + xml_size, space, format, args);
    va_end(args);
    if (size < 0 || static_cast<size_t>(size) >= space) return false;
    xml_size += size;
    return true;
}

bool append_list(const char *id, unsigned row, unsigned count) {
    if (!append_xml("<list id=\"%s\" title=\"list_title%u\" key=\"%s\" default_value=\"0\">", id, row, id)) return false;
    for (unsigned i = 0; i < count; ++i) {
        if (!append_xml("<list_item id=\"%s_%u\" title=\"list_option%u_%u\" value=\"%u\"/>",
                        id, i, row, i, i)) return false;
    }
    return append_xml("</list>");
}

bool build_settings_xml() {
    xml_size = 0;
    if (!append_xml("<application_settings version=\"1.0\" bg_color=\"8.0, 12.0, 25.0, 112.0\">"
                    "<setting_list id=\"vitube_options\" title=\"title\">"
                    "<label id=\"message\" title=\"description\" style=\"heading\"/>")) return false;
    for (unsigned i = 0; i < preference_count; ++i) {
        char name[24];
        snprintf(name, sizeof name, "vt_pref%u", i);
        if (!append_list(name, i, preference_sizes[i])) return false;
    }
    for (unsigned size = 1; size <= max_choices; ++size) {
        char name[24];
        snprintf(name, sizeof name, "vt_picker%u", size);
        if (!append_list(name, 0, size)) return false;
    }
    if (!append_xml("<setting_list id=\"vitube_about\" title=\"about_title\" style=\"edit\">"
                    "<label id=\"about_message\" title=\"about_body\" style=\"heading\"/>"
                    "</setting_list>")) return false;
    for (unsigned i = 0; i < max_choices; ++i)
        if (!append_xml("<button id=\"action%u\" title=\"action%u\"/>", i, i)) return false;
    return append_xml("</setting_list></application_settings>");
}

void trace(const char *stage, int result) {
    char message[128];
    snprintf(message, sizeof message, "Settings %s: 0x%08x", stage, unsigned(result));
    vt_paf_log(message);
}

paf::wstring wide(const char *text) {
    paf::wstring result;
    paf::common::Utf8ToUtf16(text ? text : "", &result);
    return result;
}

void page(const char *, int32_t) {}
bool indexed_id(const char *id, const char *prefix, unsigned &index) {
    const size_t length = strlen(prefix);
    if (strncmp(id, prefix, length) || id[length] < '0' || id[length] > '9') return false;
    char *end;
    const unsigned long value = strtoul(id + length, &end, 10);
    if (*end || value > max_choices) return false;
    index = static_cast<unsigned>(value);
    return true;
}

unsigned text_index(unsigned row, unsigned item) { return list_string_base + row * (max_choices + 1) + item; }

int32_t visible(const char *id, bool *value) {
    *value = true;
    unsigned index;
    if (!strcmp(id, "message")) *value = has_description;
    else if (!strcmp(id, "vitube_about") || !strcmp(id, "about_message")) *value = has_about;
    else if (indexed_id(id, "action", index)) *value = index < choice_count;
    else if (indexed_id(id, "vt_picker", index)) *value = !on_changed && list_count == 1 && index == lists[0].count;
    else if (indexed_id(id, "vt_pref", index)) *value = on_changed && index < list_count;
    return 0;
}
int32_t precreate(const char *, sce::AppSettings::Element *) { return 0; }
// The About text stays a plain heading label; taps on it are counted here.
// The label itself never receives a touch (01.61, 01.62). 01.63 listened on
// it and five ancestors: on the device every tap reached the fourth ancestor
// only, so that is where the listener goes. If that container outlives the
// page it collects one more listener per visit, so listeners firing within
// tap_gap_us of each other count as one tap; real taps are 150 ms or more apart.
constexpr unsigned about_tap_level = 4;
constexpr uint64_t tap_gap_us = 60000;
uint64_t last_tap_us;
void about_touched(int32_t, paf::ui::Handler *, paf::ui::Event *, void *) {
    if (!active || closing || pending_open || selected_command || !unlock_command) return;
    const uint64_t now = sceKernelGetProcessTimeWide();
    if (version_taps && now - last_tap_us < tap_gap_us) return;
    last_tap_us = now;
    ++version_taps;
    char trace[64];
    snprintf(trace, sizeof trace, "About text tap %u of %u", version_taps, unlock_taps);
    vt_paf_log(trace);
    if (version_taps < unlock_taps) return;
    vt_paf_log("About text unlocked the Debug menu");
    selected_command = unlock_command;
}
int32_t postcreate(const char *id, paf::ui::Widget *widget) {
    if (!widget || !has_about || !unlock_command || strcmp(id, "about_message")) return 0;
    auto *target = widget;
    for (unsigned level = 0; target && level < about_tap_level; ++level) target = target->GetParent();
    if (!target) { vt_paf_log("About text has no tap container"); return 0; }
    // Add, not Set: the firmware's own touch listeners there stay.
    target->AddEventCallback(paf::ui::Handler::CB_TOUCH_RELEASE, about_touched, nullptr);
    vt_paf_log("About text accepts taps");
    return 0;
}
int32_t surface(paf::graph::Surface **result, const char *) { *result = nullptr; return 0; }

wchar_t *get_string(const char *id) {
    if (!strcmp(id, "title")) return const_cast<wchar_t *>(strings[0].c_str());
    if (!strcmp(id, "description")) return const_cast<wchar_t *>(strings[1].c_str());
    if (has_about && !strcmp(id, "about_title")) return const_cast<wchar_t *>(strings[about_title_string].c_str());
    if (has_about && !strcmp(id, "about_body")) return const_cast<wchar_t *>(strings[about_body_string].c_str());
    unsigned index;
    if (indexed_id(id, "action", index) && index < choice_count)
        return const_cast<wchar_t *>(strings[index + 2].c_str());
    if (indexed_id(id, "list_title", index) && index < list_count)
        return const_cast<wchar_t *>(strings[text_index(index, 0)].c_str());
    unsigned row, item;
    int end = 0;
    if (sscanf(id, "list_option%u_%u%n", &row, &item, &end) == 2 && end && !id[end] &&
        row < list_count && item < lists[row].count)
        return const_cast<wchar_t *>(strings[text_index(row, item + 1)].c_str());
    return const_cast<wchar_t *>(L"");
}

int32_t press_action(const char *id, const char *) {
    if (!active || closing || pending_open || selected_command) return 0;
    unsigned index;
    if (indexed_id(id, "action", index) && index < choice_count)
        selected_command = commands[index];
    return 0;
}

int32_t press(const char *id, const char *value) {
    if (!active || closing || pending_open || selected_command) return 0;
    unsigned row = 0, count;
    if (on_changed) {
        if (!indexed_id(id, "vt_pref", row) || row >= list_count) return press_action(id, value);
    } else if (list_count != 1 || !indexed_id(id, "vt_picker", count) || count != lists[0].count)
        return press_action(id, value);
    if (!value || *value < '0' || *value > '9') return 0;
    char *end;
    const unsigned long item = strtoul(value, &end, 10);
    auto &list = lists[row];
    if (*end || item >= list.count) return 0;
    if (on_changed) {
        if (static_cast<int>(item) == list.selection) return 0;
        list.selection = static_cast<int>(item);
        list.pending_command = list.commands[item];
    } else selected_command = list.commands[item];
    return 0;
}

void terminated(int32_t result) {
    trace("page closed", result);
    active = closing = pending_open = false;
    finished = true;
}

int find_module(const char *name, const char *file) {
    SceUID modules[128];
    SceSize count = 128;
    int result = sceKernelGetModuleList(0xff, modules, &count);
    if (result < 0) return result;
    if (count > 128) count = 128;
    for (SceSize i = 0; i < count; ++i) {
        SceKernelModuleInfo info = {};
        info.size = sizeof info;
        if (sceKernelGetModuleInfo(modules[i], &info) < 0) continue;
        info.module_name[sizeof info.module_name - 1] = 0;
        info.path[sizeof info.path - 1] = 0;
        if (!strcmp(info.module_name, name) || strstr(info.path, file)) return modules[i];
    }
    return -1;
}

bool callbacks_ready() {
    // The 00.16 core reaches PC=0 through an unresolved PluginSetParamCB
    // while AppSettings is absent. Module loader failure must never reach
    // one of its weak import thunks. This also runs on PAF's loader thread.
    if (find_module("SceAppSettings", "/app_settings.suprx") >= 0) return true;
    failure_reason = S_ERR_SETTINGS_MODULE;
    set_state(Failed);
    return false;
}

void set_param(paf::Plugin::InitParam2 *param) {
    if (callbacks_ready()) sce::AppSettings::PluginSetParamCB(param);
}
void plugin_init(paf::Plugin *plugin) {
    if (callbacks_ready()) sce::AppSettings::PluginInitCB(plugin);
}
void plugin_start(paf::Plugin *plugin) {
    if (callbacks_ready()) sce::AppSettings::PluginStartCB(plugin);
}
void plugin_stop(paf::Plugin *plugin) {
    if (callbacks_ready()) sce::AppSettings::PluginStopCB(plugin);
}
void plugin_exit(paf::Plugin *plugin) {
    if (callbacks_ready()) sce::AppSettings::PluginExitCB(plugin);
}

void loaded(paf::Plugin *plugin) {
    // May run on the PAF loader thread. Publish only; no newlib/PTE I/O here.
    if (!plugin || !callbacks_ready()) { set_state(Failed); return; }
    settings_plugin = plugin;
    set_state(Loaded);
}

void initialize_instance() {
    // Called after asynchronous loading, from the main update, never a button.
    if (!settings_plugin->GetInterface(1)) {
        set_state(Failed);
        vt_paf_log("Settings interface 1 unavailable");
        return;
    }
    int32_t error = 0;
    sce::AppSettings::InitParam init;
    if (!build_settings_xml()) { set_state(Failed); vt_paf_log("Settings XML exceeds capacity"); return; }
    init.xml_file = paf::MemFile::Open(settings_xml, xml_size, &error);
    init.alloc_cb = sce_paf_malloc;
    init.realloc_cb = sce_paf_realloc;
    init.free_cb = sce_paf_free;
    init.safemem_offset = 0;
    init.safemem_size = 0x400;
    vt_paf_log("Settings initializing persistent instance");
    int result = error < 0 ? error : sce::AppSettings::GetInstance(init, &settings);
    trace("GetInstance", result);
    if (result < 0 || !settings) { set_state(Failed); return; }
    result = settings->Initialize();
    trace("Initialize", result);
    if (result < 0) { set_state(Failed); return; }
    strings = new paf::wstring[about_body_string + 1];
    memset(&callbacks, 0, sizeof callbacks);
    callbacks.onStartPageTransitionCb = callbacks.onPageActivateCb = callbacks.onPageDeactivateCb = page;
    callbacks.onCheckVisible = visible;
    callbacks.onPreCreateCb = precreate;
    callbacks.onPostCreateCb = postcreate;
    callbacks.onPressCb = press;
    callbacks.onPressCb2 = press_action;
    callbacks.onTermCb = terminated;
    callbacks.onGetStringCb = get_string;
    callbacks.onGetSurfaceCb = surface;
    set_state(Ready);
    vt_paf_log("Settings ready (persistent instance)");
}
}

void vt_settings_begin(const unsigned *sizes, unsigned count) {
    if (__atomic_load_n(&plugin_state, __ATOMIC_ACQUIRE) != NotStarted) return;
    if (count > max_preference_rows || (count && !sizes)) return;
    for (unsigned i = 0; i < count; ++i) if (!sizes[i] || sizes[i] > max_choices) return;
    for (unsigned i = 0; i < count; ++i) preference_sizes[i] = sizes[i];
    preference_count = count;
    SceAppUtilInitParam app_init = {};
    SceAppUtilBootParam app_boot = {};
    // Keep AppUtil alive for firmware settings' SafeMemory/INI operations.
    int result = sceAppUtilInit(&app_init, &app_boot);
    trace("AppUtil init", result);
    if (result < 0) { set_state(Failed); return; }
    const SceSysmoduleInternalModuleId modules[] = {SCE_SYSMODULE_INTERNAL_BXCE,
        SCE_SYSMODULE_INTERNAL_INI_FILE_PROCESSOR, SCE_SYSMODULE_INTERNAL_COMMON_GUI_DIALOG};
    for (auto module : modules) trace("dependency", sceSysmoduleLoadModuleInternal(module));
    // NetStream explicitly loads Sony libc; a newlib application does not
    // receive that dependency automatically. Use PAF's module registry so
    // Plugin's module_file reference reuses the correctly started module.
    vt_paf_log("Settings loading Sony libc");
    if (find_module("SceLibc", "/libc.suprx") < 0)
        sony_libc = new paf::Module("vs0:sys/external/libc.suprx");
    int module_id = find_module("SceLibc", "/libc.suprx");
    trace("Sony libc module", module_id);
    if (module_id < 0) {
        failure_reason = S_ERR_SETTINGS_LIBC;
        set_state(Failed);
        return;
    }
    vt_paf_log("Settings loading app_settings module");
    settings_module = new paf::Module("vs0:vsh/common/app_settings.suprx");
    module_id = find_module("SceAppSettings", "/app_settings.suprx");
    trace("AppSettings module", module_id);
    if (module_id < 0) {
        failure_reason = S_ERR_SETTINGS_APPSETTINGS;
        set_state(Failed);
        return;
    }
    paf::Plugin::InitParam init;
    init.name = "app_settings_plugin";
    init.caller_name = "__main__";
    init.resource_file = "vs0:vsh/common/app_settings_plugin.rco";
    init.module_file = "vs0:vsh/common/app_settings.suprx";
    init.draw_priority = 0x96;
    init.set_param_func = set_param;
    init.init_func = plugin_init;
    init.start_func = plugin_start;
    init.stop_func = plugin_stop;
    init.exit_func = plugin_exit;
    set_state(Loading);
    vt_paf_log("Settings loading asynchronously");
    paf::Plugin::LoadAsync(init, loaded, paf::Plugin::LoadUnloadOption_DontLockInputDevice);
}

bool vt_settings_active() { return active; }
paf::Plugin *vt_settings_resources() {
    return __atomic_load_n(&plugin_state, __ATOMIC_ACQUIRE) == Ready ? settings_plugin : nullptr;
}

const char *vt_settings_error() {
    int state = __atomic_load_n(&plugin_state, __ATOMIC_ACQUIRE);
    if (failure_reason >= 0) return failure_text();
    if (state == NotStarted || state == Loading || state == Loaded)
        return vt_str(S_ERR_SETTINGS_LOADING);
    return vt_str(S_ERR_SETTINGS_OPEN);
}

static int sync_list_selections() {
    if (list_count && !callbacks_ready()) return -1;
    for (unsigned row = 0; row < list_count; ++row) {
        char key[24];
        if (on_changed) snprintf(key, sizeof key, "vt_pref%u", row);
        else snprintf(key, sizeof key, "vt_picker%u", lists[row].count);
        const int result = settings->SetInt(key, lists[row].selection);
        if (result < 0) return result;
    }
    return 0;
}

void vt_settings_update() {
    int state = __atomic_load_n(&plugin_state, __ATOMIC_ACQUIRE);
    if (state == Loaded) {
        initialize_instance();
        state = __atomic_load_n(&plugin_state, __ATOMIC_ACQUIRE);
    }
    if (state == Failed && !failure_reported) {
        failure_reported = true;
        vt_paf_log(failure_reason >= 0 ? failure_text() : "Settings initialization failed");
    }
    if (state != Ready) return;
    if (pending_open) {
        pending_open = false;
        auto *interface = static_cast<sce::AppSettings::Interface *>(settings_plugin->GetInterface(1));
        vt_paf_log("Settings showing page");
        int result = interface ? sync_list_selections() : -1;
        if (result >= 0) result = interface->Show(&callbacks);
        trace("Show", result);
        if (result < 0) {
            active = false;
            failure_reason = S_ERR_SETTINGS_SHOW;
            selected_command = VT_SETTINGS_FAILED;
            finished = true;
        }
    }
    if (on_changed) {
        for (unsigned row = 0; row < list_count; ++row) {
            const int command = lists[row].pending_command;
            lists[row].pending_command = 0;
            if (command) on_changed(command);
        }
    }
    if (selected_command && active && !closing) vt_settings_close();
    if (!finished) return;
    finished = false;
    auto closed = on_closed;
    int command = selected_command;
    on_closed = nullptr;
    on_changed = nullptr;
    selected_command = 0;
    // The native singleton, XML and strings survive ordinary page dismissal.
    // Never call AppSettings::Terminate() from a settings page's onTerm callback.
    if (closed) closed(command);
}

bool vt_settings_open(const char *title, const char *description,
                      const VtSettingChoice *choices, unsigned count, VtSettingsClosed closed,
                      const VtSettingList *rows, unsigned rows_count, VtSettingsClosed changed,
                      const VtSettingsAbout *about) {
    if (__atomic_load_n(&plugin_state, __ATOMIC_ACQUIRE) != Ready || active || finished ||
        count > max_choices || (!count && !rows_count) || (count && !choices) ||
        (rows_count && !rows) || (changed ? rows_count != preference_count : rows_count > 1)) return false;
    for (unsigned row = 0; row < rows_count; ++row) {
        const auto &values = rows[row];
        if (!values.count || values.count > max_choices || !values.choices ||
            values.selected < -1 || values.selected >= static_cast<int>(values.count) ||
            (changed && values.count != preference_sizes[row])) return false;
    }
    failure_reason = -1;
    strings[0] = wide(title);
    strings[1] = wide(description);
    choice_count = count;
    has_description = description && description[0];
    has_about = about && about->title && about->title[0];
    if (has_about) {
        strings[about_title_string] = wide(about->title);
        strings[about_body_string] = wide(about->body);
    }
    version_taps = 0;
    unlock_taps = has_about ? about->unlock_taps : 0;
    unlock_command = has_about && unlock_taps ? about->unlock_command : 0;
    for (unsigned i = 0; i < count; ++i) {
        strings[i + 2] = wide(choices[i].label);
        commands[i] = choices[i].command;
    }
    list_count = rows_count;
    for (unsigned row = 0; row < rows_count; ++row) {
        const auto &values = rows[row];
        lists[row] = {};
        lists[row].count = values.count;
        lists[row].selection = values.selected;
        strings[text_index(row, 0)] = wide(values.title);
        for (unsigned i = 0; i < values.count; ++i) {
            strings[text_index(row, i + 1)] = wide(values.choices[i].label);
            lists[row].commands[i] = values.choices[i].command;
        }
    }
    on_closed = closed;
    on_changed = changed;
    selected_command = 0;
    closing = false;
    // Queue Show so the caller deactivates its input before the native page
    // receives focus, and the button callback returns before it opens.
    active = pending_open = true;
    return true;
}

void vt_settings_close() {
    if (!active || closing || !settings_plugin) return;
    if (pending_open) { terminated(0); return; }
    // AppSettings names the page after the XML setting_list, not a firmware
    // constant. 0xF6C9D4C0 belongs to BHBB's "bhbb_options" page.
    auto *root = settings_plugin->PageRoot("vitube_options");
    auto *button = root ? root->FindChild(paf::IDParam(uint32_t(0x8211F03F))) : nullptr;
    if (!button) return;  // Page not built yet; the caller retries.
    closing = true;
    paf::ui::Event event(paf::ui::EV_COMMAND, paf::ui::Event::MODE_DISPATCH,
        paf::ui::Event::ROUTE_FORWARD, 0, 0, 0, 0, 0);
    button->DoEvent(paf::ui::Button::CB_BTN_DECIDE, &event);
}
