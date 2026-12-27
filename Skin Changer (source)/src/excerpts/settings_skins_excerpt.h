// EXCERPT - not a standalone file.
// From: src\settings.h, lines 1255-1272 of the full Aether source (copied 2026-10-27).
// settings::skins - lives inside namespace settings { ... }.

	// Misc > Skin Changer (features/misc/SkinChanger.cpp).  The picks themselves
	// are kept by name in the skin changer and written to the config as one
	// "sk.picks" line.
	namespace skins
	{
		inline bool enabled{ true };
		inline bool auto_reapply{ true };      // put picks back after a new match rebuilds the viewmodels
		inline bool strip_unmatched{ false };  // move base parts the skin has no copy of out of the weapon
		inline bool follow_held{ false };      // the menu's weapon list jumps to the weapon in hand
		inline bool allow_misfit{ false };     // apply part-mismatch skins on a default weapon anyway (may look broken)

		// The standalone Cosmetics window: open, where it was left, and its
		// hotkey (virtual key, 0 = none).  Negative x = first open, placed by Aether.
		inline bool  window_open{ false };
		inline float window_x{ -1.f };
		inline float window_y{ -1.f };
		inline int   window_key{ 0 };
	}

// --- lines 1274-1281 (wrap changer settings; the wrap changer lives in SkinChanger.cpp)
	// Wrap changer (features/misc/SkinChanger.cpp, Misc > Wrap Changer).  The
	// per-weapon picks are saved as "wr.picks" beside the skin picks.
	namespace wraps
	{
		inline bool enabled{ true };
		inline bool apply_all{ false };   // every weapon shows all_name
		inline char all_name[64]{};
	}
