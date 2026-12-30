/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file fontcache.cpp Cache for characters from fonts. */

#include "stdafx.h"
#include "fontcache.h"
#include "blitter/factory.hpp"
#include "gfx_layout.h"
#include "openttd.h"
#include "settings_func.h"
#include "strings_func.h"
#include "string_func.h"
#include "core/utf8.hpp"
#include "language.h"
#include "light_look.h"
#include "viewport_func.h"
#include "window_func.h"
#include "fileio_func.h"
#include "zoom_func.h"

#include "toolbar_gui.h"
#include "table/strings.h"

#include "safeguards.h"

/** Default unscaled heights for the different sizes of fonts. */
/* static */ const EnumIndexArray<int, FontSize, FontSize::End> FontCache::DEFAULT_FONT_HEIGHT{10, 6, 18, 10, 12, 10, 7};
/** Default unscaled ascenders for the different sizes of fonts. */
/* static */ const EnumIndexArray<int, FontSize, FontSize::End> FontCache::DEFAULT_FONT_ASCENDER{8, 5, 15, 8, 10, 8, 6};

FontCacheSettings _fcsettings;

/**
 * Try loading a font with any fontcache factory.
 * @param fs Font size to load.
 * @param fonttype Font type requested.
 * @param search Set if searching for the font.
 * @param font_name Font name to load.
 * @param os_handle Font handle to load.
 * @return FontCache of the font if loaded, or nullptr.
 */
/* static */ std::unique_ptr<FontCache> FontProviderManager::LoadFont(FontSize fs, FontType fonttype, bool search, const std::string &font_name, const std::any &os_handle)
{
	for (auto &provider : FontProviderManager::GetProviders()) {
		auto fc = provider->LoadFont(fs, fonttype, search, font_name, os_handle);
		if (fc != nullptr) return fc;
	}

	return nullptr;
}

/**
 * We would like to have a fallback font as the current one
 * doesn't contain all characters we need.
 * @param language_isocode the language, e.g. en_GB.
 * @param callback The function to call to check for missing glyphs.
 * @return true if a font has been set, false otherwise.
 */
/* static */ bool FontProviderManager::FindFallbackFont(const std::string &language_isocode, MissingGlyphSearcher *callback)
{
	return std::ranges::any_of(FontProviderManager::GetProviders(),
		[&](auto *provider) { return provider->FindFallbackFont(language_isocode, callback); });
}

int FontCache::GetDefaultFontHeight(FontSize fs)
{
	return FontCache::DEFAULT_FONT_HEIGHT[fs];
}

/**
 * Give the lines of the normal and of the small font some room above and below the letters, if the windows have the light look.
 * To be called whenever the height of the font has been set.
 */
void FontCache::SetLineRoom()
{
	this->line_room = 0;
	if (HasLightLook()) {
		if (this->fs == FontSize::Normal || this->fs == FontSize::MenuTitle) this->line_room = GetLightLineWidth();
		if (this->fs == FontSize::Small) this->line_room = GetLightLineWidth() / 2;
	}
	this->height += 2 * this->line_room;
	this->ascender += this->line_room;
}

EnumIndexArray<int, FontSize, FontSize::End> font_height_cache;

void UpdateFontHeightCache()
{
	for (FontSize fs : EnumRange(FontSize::End)) {
		font_height_cache[fs] = FontCache::Get(fs)->GetHeight();
	}
}

/* static */ EnumIndexArray<std::unique_ptr<FontCache>, FontSize, FontSize::End> FontCache::caches{};

/**
 * Initialise font caches with the base sprite font cache for all sizes.
 */
/* static */ void FontCache::InitializeFontCaches()
{
	for (FontSize fs : EnumRange(FontSize::End)) {
		if (FontCache::Get(fs) != nullptr) continue;
		FontCache::Register(FontProviderManager::LoadFont(fs, FontType::Sprite, false, {}, {}));
	}
}

/* Check if a glyph should be rendered with anti-aliasing. */
bool GetFontAAState()
{
	/* AA is only supported for 32 bpp */
	if (BlitterFactory::GetCurrentBlitter()->GetScreenDepth() != 32) return false;

	return _fcsettings.global_aa;
}

void SetFont(FontSize fontsize, const std::string &font, uint size)
{
	FontCacheSubSetting *setting = GetFontCacheSubSetting(fontsize);
	bool changed = false;

	if (setting->font != font) {
		setting->font = font;
		changed = true;
	}

	if (setting->size != size) {
		setting->size = size;
		changed = true;
	}

	if (!changed) return;

	if (fontsize != FontSize::Monospace) {
		/* Try to reload only the modified font. */
		CheckForMissingGlyphs(fontsize);
	} else {
		FontCache::LoadFontCaches(fontsize);
	}

	LoadStringWidthTable(fontsize);
	UpdateAllVirtCoords();
	ReInitAllWindows(true);

	if (_save_config) SaveToConfig(STCF_GENERIC);
}

/**
 * Test if a font setting uses the default font.
 * @param setting The setting to consider.
 * @return true iff the font is not configured and no fallback font data is present.
 */
static bool IsDefaultFont(const FontCacheSubSetting &setting)
{
	return setting.font.empty() && !setting.os_handle.has_value();
}

/**
 * Get the scalable font size to use for a FontSize.
 * @param fs FontSize to get the scalable font size for.
 * @return Scalable font size to use.
 */
uint GetFontCacheFontSize(FontSize fs)
{
	const FontCacheSubSetting &setting = *GetFontCacheSubSetting(fs);
	return IsDefaultFont(setting) && setting.size == 0 ? FontCache::GetDefaultFontHeight(fs) : setting.size;
}

/** Smallest height in pixels at which the clear letters are sharp. The traditional ones are made of whole pixels, and easier to read below that. */
static constexpr int MIN_CLEAR_FONT_HEIGHT = 9;

/**
 * Get the name of the default font file for a given font size.
 * @param fs Font size.
 * @param height Height in pixels that the font will have.
 * @param has_clear_letters Whether the clear letters include all those of the current language.
 * @return Name of the font file.
 */
std::string_view GetDefaultFontFile(FontSize fs, int height, bool has_clear_letters)
{
	const bool clear = has_clear_letters && height >= MIN_CLEAR_FONT_HEIGHT;
	switch (fs) {
		case FontSize::Normal:
		case FontSize::MenuTitle: return clear ? "OpenTTD-Clear.ttf" : "OpenTTD-Sans.ttf";
		case FontSize::MenuDetail: return clear ? "OpenTTD-Clear.ttf" : "OpenTTD-Small.ttf";
		case FontSize::Small: return clear ? "OpenTTD-ClearSmall.ttf" : "OpenTTD-Small.ttf";
		case FontSize::Large: return clear ? "OpenTTD-ClearLarge.ttf" : "OpenTTD-Serif.ttf";
		case FontSize::Monospace: return clear ? "OpenTTD-ClearMono.ttf" : "OpenTTD-Mono.ttf";
		case FontSize::Menu: return "OpenTTD-Menu.ttf";
		default: NOT_REACHED();
	}
}

#if defined(WITH_FREETYPE) || defined(_WIN32) || defined(WITH_COCOA)
/**
 * Check whether the clear letters include all those of the current language.
 * @return True iff no letter is missing.
 */
static bool HasClearLetters()
{
	if (_current_language == nullptr) return true; // Loaded again as soon as there is a language.

	static std::string checked_language;
	static bool has_all;
	if (checked_language != _current_language->file) {
		std::string file = FioFindFullPath(Subdirectory::Baseset, GetDefaultFontFile(FontSize::Normal, MIN_CLEAR_FONT_HEIGHT, true));
		auto fc = file.empty() ? nullptr : FontProviderManager::LoadFont(FontSize::Normal, FontType::TrueType, true, file);
		has_all = fc != nullptr && HasAllGlyphsOfLanguage(*fc);
		checked_language = _current_language->file;
	}
	return has_all;
}

static EnumIndexArray<std::string_view, FontSize, FontSize::End> _default_font_files; ///< Default font files that are loaded.

/**
 * Get name of default font file for a given font size, with the interface as large as it is now.
 * @param fs Font size.
 * @return Name of default font file.
 */
static std::string_view GetDefaultTruetypeFont(FontSize fs)
{
	std::optional<MainToolbarScaleAdjuster> toolbar_scale;
	if (FONTSIZES_MAIN_MENU.Test(fs)) toolbar_scale.emplace();
	return GetDefaultFontFile(fs, ScaleGUITrad(FontCache::GetDefaultFontHeight(fs)), HasClearLetters());
}
#endif /* defined(WITH_FREETYPE) || defined(_WIN32) || defined(WITH_COCOA) */

/**
 * Get path of default font file for a given font size.
 * @param fs Font size.
 * @return Full path of default font file.
 */
static std::string GetDefaultTruetypeFontFile([[maybe_unused]] FontSize fs)
{
#if defined(WITH_FREETYPE) || defined(_WIN32) || defined(WITH_COCOA)
	/* Find font file. */
	_default_font_files[fs] = GetDefaultTruetypeFont(fs);
	return FioFindFullPath(Subdirectory::Baseset, _default_font_files[fs]);
#else
	return {};
#endif /* defined(WITH_FREETYPE) || defined(_WIN32) || defined(WITH_COCOA) */
}

/**
 * Get font to use for a given font size.
 * @param fs Font size.
 * @return If configured, the font name to use, or the path of the default TrueType font if sprites are not preferred.
 */
static std::string GetFontCacheFontName(FontSize fs)
{
	_default_font_files[fs] = {};
	const FontCacheSubSetting *settings = GetFontCacheSubSetting(fs);
	if (!settings->font.empty()) return settings->font;
	if (_fcsettings.prefer_sprite) return {};
	return GetDefaultTruetypeFontFile(fs);
}

/**
 * Register a FontCache for its font size.
 * @param fc FontCache to register.
 */
/* static */ void FontCache::Register(std::unique_ptr<FontCache> &&fc)
{
	if (fc == nullptr) return;

	FontSize fs = fc->fs;

	fc->parent = std::move(FontCache::caches[fs]);
	font_height_cache[fs] = fc->height;
	FontCache::caches[fs] = std::move(fc);
}

/**
 * Add a fallback font, with optional OS-specific handle.
 * @param fontsizes Fontsizes to add fallback to.
 * @param name Name of font to add.
 * @param os_handle OS-specific handle or data of font.
 */
/* static */ void FontCache::AddFallback(FontSizes fontsizes, std::string_view name, const std::any &os_handle)
{
	for (FontSize fs : fontsizes) {
		GetFontCacheSubSetting(fs)->font = name;
		GetFontCacheSubSetting(fs)->os_handle = os_handle;
	}
}

/**
 * Test a fallback font, with optional OS-specific handle, for specific glyphs.
 * @param fontsizes The fontsizes the font will be used for.
 * @param glyphs Glyphs to search for.
 * @param name Name of font to test.
 * @param os_handle OS-specific handle or data of font.
 * @return true iff the font can be used.
 */
/* static */ bool FontCache::TryFallback(FontSizes, std::span<const char32_t> glyphs, const std::string &name, const std::any &os_handle)
{
	/* Load the font without registering it. The font size does not matter. */
	auto fc = FontProviderManager::LoadFont(FontSize::Normal, FontType::TrueType, false, name, os_handle);
	if (fc == nullptr) return false;

	size_t matching_chars = 0;
	for (const char32_t &c : glyphs) {
		if (fc->MapCharToGlyph(c, false) != 0) ++matching_chars;
	}

	if (matching_chars < glyphs.size()) {
		Debug(fontcache, 1, "Font \"{}\" misses {} glyphs", name, glyphs.size() - matching_chars);
		return false;
	}

	return true;
}

/**
 * Check whether a font has all letters the main menu needs in the current language.
 * @param fc The font.
 * @return True iff no letter is missing.
 */
static bool HasMainMenuGlyphs(FontCache &fc)
{
	if (_current_language == nullptr) return true; // Loaded again as soon as there is a language.

	static constexpr StringID strings[] = {
		STR_INTRO_NEW_GAME, STR_INTRO_PLAY_HEIGHTMAP, STR_INTRO_PLAY_SCENARIO, STR_INTRO_LOAD_GAME, STR_INTRO_HIGHSCORE, STR_INTRO_MULTIPLAYER,
		STR_INTRO_GAME_OPTIONS, STR_INTRO_ONLINE_CONTENT, STR_INTRO_SCENARIO_EDITOR, STR_INTRO_HELP, STR_INTRO_QUIT,
	};
	return std::ranges::all_of(strings, [&fc](StringID string) {
		const std::string text = GetString(string);
		return std::ranges::all_of(Utf8View(text), [&fc](char32_t c) { return !IsPrintable(c) || IsTextDirectionChar(c) || fc.MapCharToGlyph(c, false) != 0; });
	});
}

/**
 * (Re)initialize the font cache related things, i.e. load the non-sprite fonts.
 * @param fontsizes Font sizes to be initialised.
 */
/* static */ void FontCache::LoadFontCaches(FontSizes fontsizes)
{
	FontCache::InitializeFontCaches();

	/* The normal font stands in for that of the main menu where that lacks letters, so they are loaded together. */
	if (fontsizes.Test(FontSize::Normal)) fontsizes.Set(FONTSIZES_MAIN_MENU);

	for (FontSize fs : fontsizes.IterateSetBits()) {
		Layouter::ResetFontCache(fs);

		/* Unload everything except the sprite font cache. */
		while (FontCache::Get(fs)->HasParent()) {
			FontCache::caches[fs] = std::move(FontCache::caches[fs]->parent);
		}

		FontCacheSubSetting *settings = GetFontCacheSubSetting(fs);

		std::string font_name = GetFontCacheFontName(fs);
		auto fc = font_name.empty() ? nullptr : FontProviderManager::LoadFont(fs, FontType::TrueType, true, font_name, settings->os_handle);

		if (fs == FontSize::Menu && (fc == nullptr || !HasMainMenuGlyphs(*fc))) {
			settings = GetFontCacheSubSetting(FontSize::Normal);
			font_name = GetFontCacheFontName(FontSize::Normal);
			fc = font_name.empty() ? nullptr : FontProviderManager::LoadFont(fs, FontType::TrueType, true, font_name, settings->os_handle);
		}

		FontCache::Register(std::move(fc));
	}
}

/** Load the default fonts again whose file depends on the size of the interface, if that size calls for another one now. */
/* static */ void FontCache::UpdateDefaultFonts()
{
#if defined(WITH_FREETYPE) || defined(_WIN32) || defined(WITH_COCOA)
	FontSizes changed{};
	for (FontSize fs : FONTSIZES_ALL) {
		if (!_default_font_files[fs].empty() && _default_font_files[fs] != GetDefaultTruetypeFont(fs)) changed.Set(fs);
	}
	if (changed.Any()) FontCache::LoadFontCaches(changed);
#endif /* defined(WITH_FREETYPE) || defined(_WIN32) || defined(WITH_COCOA) */
}

/**
 * Make room for the letters.
 * @param width Width in pixels.
 * @param ascender Rows above the line that the letters stand on.
 * @param descender Rows below it.
 */
void LargeLine::Resize(int width, int ascender, int descender)
{
	this->width = std::max(width, 0);
	this->height = std::max(ascender + descender, 0);
	this->baseline = ascender;
	this->cover.assign(static_cast<size_t>(this->width) * this->height, 0);
}

/**
 * Put a letter into the line. What is outside of it is left out.
 * @param x Left end of the letter.
 * @param top Rows from the line that the letters stand on up to the top of this one.
 * @param width Width of the letter in pixels.
 * @param height Height of the letter in pixels.
 * @param pitch Bytes from one row to the next.
 * @param cover How much of each pixel the letter covers.
 * @param largest The number that says that all of a pixel is covered.
 */
void LargeLine::Add(int x, int top, int width, int height, int pitch, const uint8_t *cover, int largest)
{
	for (int row = 0; row < height; row++) {
		const int y = this->baseline - top + row;
		if (y < 0 || y >= this->height) continue;
		for (int column = 0; column < width; column++) {
			if (x + column < 0 || x + column >= this->width) continue;
			uint8_t &pixel = this->cover[static_cast<size_t>(y) * this->width + x + column];
			pixel = std::max(pixel, ClampTo<uint8_t>(cover[row * pitch + column] * UINT8_MAX / largest));
		}
	}
}

/**
 * Clear cached information for the specified font caches.
 * @param fontsizes Font sizes to clear.
 */
/* static */ void FontCache::ClearFontCaches(FontSizes fontsizes)
{
	for (FontSize fs : fontsizes.IterateSetBits()) {
		FontCache::Get(fs)->ClearFontCache();
	}
}

/**
 * Free everything allocated w.r.t. fonts.
 */
/* static */ void FontCache::UninitializeFontCaches()
{
	for (auto &fc : FontCache::caches) {
		fc.reset();
	}
}
