#include "console.h"
#include "../../settings.h"
#include <features/config/config.h>
#include <windows.h>
#include <thread>
#include <chrono>

namespace console
{
	void run()
	{
		using namespace std::chrono_literals;

		static bool was_hidden = false;

		for (;;)
		{
			std::this_thread::sleep_for(50ms);

			bool should_hide = settings::menu::hide_console || external_config::hide_console;

			HWND console_window = GetConsoleWindow();
			if (!console_window)
			{
				continue;
			}

			static bool console_icon_set = false;
			if (!console_icon_set)
			{
				HINSTANCE instance = GetModuleHandleW(nullptr);
				HICON small_icon = static_cast<HICON>(LoadImageW(instance, MAKEINTRESOURCEW(101), IMAGE_ICON, 16, 16, LR_DEFAULTCOLOR));
				HICON large_icon = static_cast<HICON>(LoadImageW(instance, MAKEINTRESOURCEW(101), IMAGE_ICON, 32, 32, LR_DEFAULTCOLOR));
				if (small_icon) SendMessageW(console_window, WM_SETICON, ICON_SMALL, reinterpret_cast<LPARAM>(small_icon));
				if (large_icon) SendMessageW(console_window, WM_SETICON, ICON_BIG, reinterpret_cast<LPARAM>(large_icon));
				console_icon_set = (small_icon != nullptr || large_icon != nullptr);
			}

			if (should_hide)
			{
				if (!was_hidden || IsWindowVisible(console_window))
				{
					ShowWindow(console_window, SW_HIDE);
					was_hidden = true;
				}
			}
			else
			{
				if (was_hidden || !IsWindowVisible(console_window))
				{
					ShowWindow(console_window, SW_SHOW);
					SetForegroundWindow(console_window);
					was_hidden = false;
				}
			}
		}
	}
}
