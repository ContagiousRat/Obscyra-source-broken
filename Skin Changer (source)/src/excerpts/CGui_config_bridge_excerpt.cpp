// EXCERPT - not a standalone file.
// From: src\gui\CGui.cpp (copied 2026-10-27). The lines where configs load and save the skin/wrap picks.

// --- lines 125-130
        int iv = 0;
        const bool bv = val == "1";
        if (key == "sk.picks")    { skinchanger::load_selections(val); return true; }
        if (key == "wr.picks")    { skinchanger::load_wraps(val); return true; }
        if (key == "sk.favs")     { skinchanger::load_favourites(val); return true; }
        if (key == "ui.theme")

// --- lines 185-190
        s << "schema=" << kSchema << "\n";
        for (const Entry& e : registry()) s << e.key << "=" << to_text(e) << "\n";
        s << "sk.picks=" << skinchanger::save_selections() << "\n";
        s << "wr.picks=" << skinchanger::save_wraps() << "\n";
        s << "sk.favs=" << skinchanger::save_favourites() << "\n";
        // Keys this version does not know (a newer Aether's) are kept.

// --- lines 229-234
            for (std::size_t i = 0; i < reg.size(); ++i)
                if (!present.count(reg[i].key)) { from_text(reg[i], defaults()[i]); ++defaulted; }
        if (!present.count("sk.picks")) skinchanger::load_selections("");
        if (!present.count("wr.picks")) skinchanger::load_wraps("");
        if (!present.count("sk.favs")) skinchanger::load_favourites("");
        if (!present.count("ui.theme")) { apply_theme(settings::theme::index); aether::glass::apply(ImGui::GetStyle()); }

