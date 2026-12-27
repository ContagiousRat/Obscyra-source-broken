// EXCERPT - not a standalone file.
// From: src\gui\ConfigStore.h, lines 938-953 of the full Aether source (copied 2026-10-27).
// The skin/wrap config keys inside the config registry (B = bool, F = float, I = int, S = string). The picks themselves (sk.picks, wr.picks, sk.favs) are text lines handled in CGui.cpp - see CGui_config_bridge_excerpt.cpp.

        B("sk.enabled", settings::skins::enabled);
        B("sk.reapply", settings::skins::auto_reapply);
        B("sk.strip", settings::skins::strip_unmatched);
        B("sk.follow", settings::skins::follow_held);
        I("ui.layout", settings::menu::layout);
        B("ui.layout_chosen", settings::menu::layout_chosen);
        B("ui.top_nav", settings::menu::top_nav);
        B("ui.two_columns", settings::menu::two_columns);
        B("sk.misfit", settings::skins::allow_misfit);
        B("sk.win_open", settings::skins::window_open);
        F("sk.win_x", settings::skins::window_x);
        F("sk.win_y", settings::skins::window_y);
        I("sk.win_key", settings::skins::window_key);
        B("wr.enabled", settings::wraps::enabled);
        B("wr.all", settings::wraps::apply_all);
        S("wr.all_name", settings::wraps::all_name, sizeof settings::wraps::all_name);
