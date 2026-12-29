// Opens the built CLAP plugin's window inside another, as a DAW does, and uses its settings with the
// mouse and the keyboard. Windows only. Writes what it sees to the folder it is given.

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <clap/clap.h>

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace {

const clap_plugin_t* gPlugin = nullptr;
HWND gHost = nullptr;

/** The menu that is open, if any. */
HWND openMenu() {
  HWND menu = nullptr;
  while ((menu = FindWindowExW(nullptr, menu, L"#32768", nullptr)))
    if (IsWindowVisible(menu)) return menu;
  return nullptr;
}

void picture(const std::string& path) {
  const int w = GetSystemMetrics(SM_CXSCREEN), h = GetSystemMetrics(SM_CYSCREEN);
  HDC screen = GetDC(nullptr), memory = CreateCompatibleDC(screen);
  HBITMAP bitmap = CreateCompatibleBitmap(screen, w, h);
  SelectObject(memory, bitmap);
  BitBlt(memory, 0, 0, w, h, screen, 0, 0, SRCCOPY | CAPTUREBLT);
  BITMAPINFOHEADER info = {sizeof(info), w, h, 1, 24, BI_RGB};
  const int row = (w * 3 + 3) & ~3;
  std::vector<char> pixels(static_cast<size_t>(row) * h);
  GetDIBits(memory, bitmap, 0, h, pixels.data(), reinterpret_cast<BITMAPINFO*>(&info), DIB_RGB_COLORS);
  BITMAPFILEHEADER file = {0x4D42, 0, 0, 0, sizeof(file) + sizeof(info)};
  if (FILE* out = std::fopen(path.c_str(), "wb")) {
    std::fwrite(&file, sizeof(file), 1, out);
    std::fwrite(&info, sizeof(info), 1, out);
    std::fwrite(pixels.data(), pixels.size(), 1, out);
    std::fclose(out);
  }
  DeleteDC(memory);
  DeleteObject(bitmap);
  ReleaseDC(nullptr, screen);
}

void button(DWORD flags) {
  INPUT input = {};
  input.type = INPUT_MOUSE;
  input.mi.dwFlags = flags;
  SendInput(1, &input, sizeof(input));
}

void click(int x, int y, int hold) {
  SetCursorPos(x, y);
  Sleep(150);
  button(MOUSEEVENTF_LEFTDOWN);
  Sleep(hold);
  button(MOUSEEVENTF_LEFTUP);
}

void type(WORD key) {
  INPUT input = {};
  input.type = INPUT_KEYBOARD;
  input.ki.wVk = key;
  SendInput(1, &input, sizeof(input));
  input.ki.dwFlags = KEYEVENTF_KEYUP;
  SendInput(1, &input, sizeof(input));
  Sleep(50);
}

double valueOf(const char* name) {
  const auto* params = static_cast<const clap_plugin_params_t*>(gPlugin->get_extension(gPlugin, CLAP_EXT_PARAMS));
  clap_param_info_t info;
  double value = -1;
  for (uint32_t i = 0; i < params->count(gPlugin); i++)
    if (params->get_info(gPlugin, i, &info) && !std::strcmp(info.name, name)) params->get_value(gPlugin, info.id, &value);
  return value;
}

std::string gFolder;
int gFailures = 0;

void check(const char* param, double expected) {
  const double value = valueOf(param);
  std::printf("  %s is %g\n", param, value);
  if (value != expected) {
    std::printf("  and not %g\n", expected);
    gFailures++;
  }
}

/** The user, on a thread of its own: the menu keeps the window's thread busy. */
DWORD WINAPI user(void*) {
  Sleep(3000);
  HWND view = GetWindow(gHost, GW_CHILD);
  RECT r;
  GetWindowRect(view, &r);
  std::printf("view %ld,%ld %ld,%ld foreground %d\n", r.left, r.top, r.right, r.bottom, GetForegroundWindow() == gHost);
  const double scale = (r.right - r.left) / 1100.0;
  const struct {
    const char* name;
    int x, y;
    /** The setting that the second choice of the menu changes to 1. */
    const char* param;
  } menus[] = {{"fill", 70, 607, nullptr}, {"signature", 1010, 60, "Time signature"}, {"rows", 1010, 227, "Extra rows"}};
  for (const auto& menu : menus) {
    for (const int hold : {60, 400}) {
      const int x = r.left + static_cast<int>(menu.x * scale), y = r.top + static_cast<int>(menu.y * scale);
      click(x, y, hold);
      std::string seen;
      for (int i = 0; i < 8; i++) {
        seen += openMenu() ? '#' : '.';
        if (i == 3) picture(gFolder + "/" + menu.name + std::to_string(hold) + ".bmp");
        Sleep(150);
      }
      const HWND open = openMenu();
      RECT m = {};
      if (open) GetWindowRect(open, &m);
      std::printf("%s, held %d ms: %s menu at %ld,%ld %ld,%ld\n", menu.name, hold, seen.c_str(), m.left, m.top, m.right, m.bottom);
      if (!open) {
        gFailures++;
      } else {
        click(m.left + 30, m.top + 34, 60);
        Sleep(400);
        if (openMenu()) {
          std::printf("  it doesn't close\n");
          gFailures++;
        }
        if (menu.param) check(menu.param, 1);
      }
      picture(gFolder + "/" + menu.name + std::to_string(hold) + "-after.bmp");
      std::fflush(stdout);
    }
  }
  // A number is typed after a click.
  click(r.left + static_cast<int>(1000 * scale), r.top + static_cast<int>(421 * scale), 60);
  Sleep(400);
  type('5');
  picture(gFolder + "/typing.bmp");
  type(VK_RETURN);
  Sleep(400);
  check("Output channel", 5);
  PostMessageW(gHost, WM_CLOSE, 0, 0);
  return 0;
}

LRESULT CALLBACK hostProc(HWND window, UINT message, WPARAM w, LPARAM l) {
  if (message == WM_CLOSE) {
    PostQuitMessage(0);
    return 0;
  }
  return DefWindowProcW(window, message, w, l);
}

}  // namespace

int main(int count, char** arguments) {
  if (count < 3) return 2;
  gFolder = arguments[2];
  HMODULE library = LoadLibraryA(arguments[1]);
  const auto* entry = library ? reinterpret_cast<const clap_plugin_entry_t*>(GetProcAddress(library, "clap_entry")) : nullptr;
  if (!entry || !entry->init(arguments[1])) return 1;

  static clap_host_t host = {CLAP_VERSION, nullptr, "Test", "", "", "1",
                             [](const clap_host_t*, const char*) -> const void* { return nullptr; },
                             [](const clap_host_t*) {}, [](const clap_host_t*) {}, [](const clap_host_t*) {}};
  const auto* factory = static_cast<const clap_plugin_factory_t*>(entry->get_factory(CLAP_PLUGIN_FACTORY_ID));
  gPlugin = factory->create_plugin(factory, &host, factory->get_plugin_descriptor(factory, 0)->id);
  gPlugin->init(gPlugin);
  const auto* gui = static_cast<const clap_plugin_gui_t*>(gPlugin->get_extension(gPlugin, CLAP_EXT_GUI));
  if (!gui || !gui->create(gPlugin, CLAP_WINDOW_API_WIN32, false)) return 1;
  uint32_t w = 0, h = 0;
  gui->get_size(gPlugin, &w, &h);
  std::printf("size %u x %u, screen %d x %d\n", w, h, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN));

  WNDCLASSW type = {};
  type.lpfnWndProc = hostProc;
  type.lpszClassName = L"SoariusTestHost";
  type.hInstance = GetModuleHandleW(nullptr);
  RegisterClassW(&type);
  gHost = CreateWindowExW(WS_EX_TOPMOST, type.lpszClassName, L"Test", WS_POPUP | WS_VISIBLE | WS_CLIPCHILDREN, 0, 0, static_cast<int>(w),
                          static_cast<int>(h), nullptr, nullptr, type.hInstance, nullptr);
  SetForegroundWindow(gHost);
  clap_window_t window = {};
  window.api = CLAP_WINDOW_API_WIN32;
  window.win32 = gHost;
  gui->set_parent(gPlugin, &window);
  gui->show(gPlugin);

  HANDLE thread = CreateThread(nullptr, 0, user, nullptr, 0, nullptr);
  MSG message;
  while (GetMessageW(&message, nullptr, 0, 0) > 0) {
    TranslateMessage(&message);
    DispatchMessageW(&message);
  }
  WaitForSingleObject(thread, 5000);
  gui->destroy(gPlugin);
  gPlugin->destroy(gPlugin);
  std::printf("%d failed\n", gFailures);
  return gFailures ? 1 : 0;
}
