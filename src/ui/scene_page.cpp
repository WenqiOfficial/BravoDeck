#include "panel.h"
#include <shobjidl.h>
#include <algorithm>

namespace deck {
namespace {
HRESULT sceneFile(HWND owner, bool saveAs, wstring& path) {
    ComPtr<IFileDialog> picker;
    auto hr = CoCreateInstance(saveAs ? CLSID_FileSaveDialog : CLSID_FileOpenDialog, nullptr,
                               CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&picker));
    if (FAILED(hr))
        return hr;
    const COMDLG_FILTERSPEC filter{L"BravoDeck 场景", L"*.bdeck"};
    DWORD flags{};
    if (FAILED(picker->GetOptions(&flags)) ||
        FAILED(picker->SetOptions(flags | FOS_FORCEFILESYSTEM | FOS_NOCHANGEDIR | FOS_DONTADDTORECENT |
                                  FOS_PATHMUSTEXIST | (saveAs ? FOS_OVERWRITEPROMPT : FOS_FILEMUSTEXIST))) ||
        FAILED(picker->SetFileTypes(1, &filter)) || FAILED(picker->SetDefaultExtension(L"bdeck")))
        return E_FAIL;
    picker->SetTitle(saveAs ? L"导出场景" : L"导入场景");
    if (saveAs)
        picker->SetFileName(L"BravoDeck.bdeck");
    hr = picker->Show(owner);
    if (FAILED(hr))
        return hr;
    ComPtr<IShellItem> item;
    PWSTR value{};
    if (FAILED(picker->GetResult(&item)) || FAILED(item->GetDisplayName(SIGDN_FILESYSPATH, &value)))
        return E_FAIL;
    path = value;
    CoTaskMemFree(value);
    return S_OK;
}

bool syncKey(int index) {
    auto tray = FindWindowW(trayClass, nullptr);
    DWORD_PTR result{};
    return tray && SendMessageTimeoutW(tray, reloadShortcut, index, 0, SMTO_ABORTIFHUNG | SMTO_BLOCK,
                                      1000, &result) && result;
}
} // namespace

void ScenePage::closeEdit() {
    if (edit)
        DestroyWindow(edit);
    if (font)
        DeleteObject(font);
    edit = nullptr;
    font = nullptr;
    fontDpi = 0;
}

void ScenePage::layoutEdit(UINT dpi) {
    if (!edit)
        return;
    if (dpi != fontDpi) {
        auto next = CreateFontW(-MulDiv(16, dpi, 96), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, 0, L"Microsoft YaHei UI");
        if (next) {
            SendMessageW(edit, WM_SETFONT, WPARAM(next), TRUE);
            if (font) DeleteObject(font);
            font = next;
            fontDpi = dpi;
        }
    }
    const auto box = scaled({131, 334, 537, 359}, dpi);
    MoveWindow(edit, box.left, box.top, box.right - box.left, box.bottom - box.top, TRUE);
}

void Panel::openScenes(int slot) {
    if (slot < 0 || slot >= slotCount || process || test)
        return;
    if (page == Page::scenes && scenes.mode != SceneMode::browse)
        return;
    setMini(false);
    change(Page::scenes);
    for (int i = 0; i < slotCount; ++i)
        scenes.slots[i] = loadSlot(i);
    sceneAction(Action::slot, slot);
}

void Panel::sceneAction(Action action, int value) {
    auto& s = scenes;
    const auto& current = s.current();
    const bool empty = current.scene.name.empty();
    auto selectDefaults = [&] {
        const bool hasAsio = s.current().scene.asioDepth != 0;
        s.selected = {true, hasAsio, hasAsio};
        s.reported = false;
    };
    auto reset = [&] {
        if (s.mode != SceneMode::browse)
            transition(true, 110);
        s.closeEdit();
        s.mode = SceneMode::browse;
        s.draft = {};
        s.keyConflict = current.key && !syncKey(s.index);
        if (IsWindowVisible(window))
            SetFocus(window);
    };
    auto persist = [&](const Slot& next) {
        if (!storeSlot(s.index, next)) {
            notify(L"场景保存失败", true);
            return;
        }
        if ((next.key != current.key || action == Action::bindShortcut) && !syncKey(s.index)) {
            const bool restored = storeSlot(s.index, current);
            syncKey(s.index);
            if (!restored) {
                s.slots[s.index] = loadSlot(s.index);
                selectDefaults();
                reset();
            }
            notify(!restored ? L"快捷键恢复失败，请核对设置" :
                   next.key ? L"快捷键不可用，请换一个" : L"快捷键停用失败", true);
            return;
        }
        s.slots[s.index] = next;
        if (s.mode != SceneMode::rename && s.mode != SceneMode::shortcut)
            selectDefaults();
        reset();
        notify(next.scene.name.empty() ? L"已删除场景" :
               action == Action::bindShortcut ? L"快捷键已更新" : L"场景已保存");
    };

    message.clear();
    error = false;
    if (action == Action::cancelScene) {
        reset();
    } else if (action == Action::acceptScene && s.mode == SceneMode::remove) {
        persist({});
    } else if (action == Action::bindShortcut && s.mode == SceneMode::shortcut && value >= 0 && value <= 9) {
        const bool duplicate = std::any_of(s.slots.begin(), s.slots.end(), [&](const Slot& slot) {
            return value && &slot != &current && slot.key == value;
        });
        if (duplicate)
            notify(L"另一个场景已使用该快捷键", true);
        else
            persist({current.scene, value});
    } else if (action == Action::acceptScene && (s.editing() || s.mode == SceneMode::importing)) {
        if (s.edit) {
            wchar_t name[nameLimit + 1]{};
            GetWindowTextW(s.edit, name, int(std::size(name)));
            s.draft.name = name;
        }
        if (s.draft.valid())
            persist({s.draft, current.key});
        else
            notify(L"请输入有效名称，首尾不能留空格", true);
    } else if (s.mode == SceneMode::browse) {
        switch (action) {
        case Action::slot:
            if (value < 0 || value >= slotCount)
                return;
            if (value != s.index && (!motion.page || motion.inner))
                transition(value < s.index, 110);
            s.index = value;
            selectDefaults();
            s.keyConflict = s.current().key && !syncKey(value);
            break;
        case Action::sceneItem:
            if (value >= 0 && value < 3 && !empty && (!value || current.scene.asioDepth)) {
                s.selected[value] = !s.selected[value];
                s.reported = false;
            }
            break;
        case Action::captureScene:
        case Action::renameScene: {
            const bool capturing = action == Action::captureScene;
            if (capturing) {
                if (pending || input || !canAdjust())
                    return;
                audio.refresh();
                asio = readAsio();
                s.draft = captureScene(audio.format, asioTarget() ? asio : Asio{});
                s.draft.name = empty ? L"场景 " + std::to_wstring(s.index + 1) : current.scene.name;
                if (!s.draft.valid()) {
                    notify(L"无法保存当前输出格式", true);
                    return;
                }
            } else if (!empty)
                s.draft = current.scene;
            else
                return;
            transition(false, 110);
            s.mode = capturing ? SceneMode::capture : SceneMode::rename;
            s.edit = CreateWindowExW(0, L"EDIT", s.draft.name.c_str(), WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL,
                                     0, 0, 0, 0, window, nullptr, GetModuleHandleW(nullptr), nullptr);
            if (!s.edit) {
                reset();
                notify(L"无法编辑场景名称", true);
                return;
            }
            s.layoutEdit(dpi);
            SendMessageW(s.edit, EM_SETLIMITTEXT, nameLimit, 0);
            SetFocus(s.edit);
            SendMessageW(s.edit, EM_SETSEL, 0, -1);
            break;
        }
        case Action::deleteScene:
            if (!empty) {
                transition(false, 306);
                s.mode = SceneMode::remove;
            }
            break;
        case Action::shortcut:
            if (!empty) {
                transition(false, 306);
                s.mode = SceneMode::shortcut;
            }
            break;
        case Action::importScene:
        case Action::exportScene: {
            const bool exporting = action == Action::exportScene;
            wstring path;
            const auto hr = sceneFile(window, exporting, path);
            if (!IsWindow(window) || page != Page::scenes)
                return;
            if (hr == HRESULT_FROM_WIN32(ERROR_CANCELLED))
                break;
            if (FAILED(hr))
                notify(L"无法打开文件选择器", true);
            else if (exporting) {
                const bool ok = writeSceneFile(path.c_str(), current.scene);
                notify(ok ? L"场景已导出" : L"导出失败，请检查文件名和权限", !ok);
            } else if (auto incoming = readSceneFile(path.c_str())) {
                transition(false, 110);
                s.draft = *incoming;
                s.mode = SceneMode::importing;
            } else
                notify(L"无法读取场景，请检查文件和版本", true);
            break;
        }
        case Action::applyScene: {
            if (empty || input || pending || !canAdjust() || test || process)
                return;
            auto choices = s.selected;
            if (!asioTarget())
                choices[1] = choices[2] = false;
            s.results = applyScene(current.scene, choices, selected.id, audio);
            s.reported = true;
            refresh(true);
            if (s.results[0] == Step::saved || s.results[0] == Step::unconfirmed)
                scan();
            break;
        }
        default: return;
        }
    }
    controls.clear();
    hover = pressed = focus = {};
    animate();
}
} // namespace deck
