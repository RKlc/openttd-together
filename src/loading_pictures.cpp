/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/**
 * @file loading_pictures.cpp The sign of the loading screen, and the bar with the small train that shows how far something is.
 *
 * Their pictures lie in a small file of their own, which is read once when the program starts. The graphics sets take up to two seconds to be read, and a player should not look at black for so long.
 * Nothing here touches the store of sprites, so a bar can be drawn while the thread of the game fills it. Everything but the reading, and the question whether there is a train and how much room it needs, belongs to the thread that draws.
 */

#include "stdafx.h"
#include "loading_pictures.h"
#include "blitter/factory.hpp"
#include "core/math_func.hpp"
#include "debug.h"
#include "fileio_func.h"
#include "light_look.h"
#include "strings_func.h"

#include <map>

#include "safeguards.h"

static constexpr std::string_view LOADING_PICTURES_FILE = "loading_screen.dat"; ///< The file, made by together/icons/loading_screen.py.

static constexpr Colour FILL_TOP{255, 214, 112}; ///< The bar at its upper edge.
static constexpr Colour FILL_END{226, 160, 44};  ///< The bar at its lower edge.

static constexpr double SMOKE_LEFT = 0.985;     ///< Where the smoke begins in its picture, from the left.
static constexpr double SMOKE_TOP = 0.84;       ///< The same from above.
static constexpr double CHIMNEY_BACK = 0.0424;  ///< How far the chimney is behind the front of the train, as a part of the length of the train.
static constexpr double CHIMNEY_TOP = 0.112;    ///< How far its top is below the top of the picture of the train, as a part of the height.

/** What is in the file. */
struct LoadingPictures {
	std::vector<LoadingPicture> signs{}; ///< The sign in all sizes, the smallest first.
	LoadingPicture train{};              ///< The train, large. It heads to the right.
	std::vector<LoadingPicture> smoke{}; ///< The pictures of the smoke, large.
};

/**
 * Read a number whose lowest byte comes first.
 * @param bytes Where it begins.
 * @param size How many bytes it has.
 * @return The number.
 */
static uint32_t ReadNumber(const uint8_t *bytes, int size)
{
	uint32_t number = 0;
	for (int i = size; i-- > 0;) number = number << 8 | bytes[i];
	return number;
}

/**
 * Read the pictures. A file that is missing or damaged only means that there is no sign and no train.
 * @return What could be read.
 */
static LoadingPictures ReadLoadingPictures()
{
	LoadingPictures result;
	size_t size = 0;
	auto file = FioFOpenFile(LOADING_PICTURES_FILE, "rb", Subdirectory::Baseset, &size);
	if (!file.has_value()) {
		Debug(misc, 0, "{} is missing: the loading screen has no pictures", LOADING_PICTURES_FILE);
		return result;
	}

	std::vector<uint8_t> data(size);
	if (fread(data.data(), 1, size, *file) != size) data.clear();

	static constexpr size_t HEAD = 8;
	static constexpr size_t ENTRY = 16;
	static constexpr uint32_t MOST_PIXELS = 1 << 22; // Far more than any of them has.
	const size_t count = data.size() < HEAD ? 0 : ReadNumber(&data[6], 2);
	const bool known = count != 0 && std::string_view(reinterpret_cast<const char *>(data.data()), 4) == "OTLS" && ReadNumber(&data[4], 2) == 1 && data.size() >= HEAD + count * ENTRY;
	for (size_t i = 0; known && i < count; i++) {
		const uint8_t *entry = &data[HEAD + i * ENTRY];
		const uint32_t kind = ReadNumber(entry, 2);
		const uint32_t bytes = ReadNumber(entry + 2, 2);
		const uint32_t frames = ReadNumber(entry + 4, 2);
		const uint32_t width = ReadNumber(entry + 6, 2);
		const uint32_t height = ReadNumber(entry + 8, 2);
		const uint32_t start = ReadNumber(entry + 12, 4);
		if ((bytes != 2 && bytes != 4) || width == 0 || height == 0 || width * height > MOST_PIXELS || start > data.size() || (data.size() - start) / (static_cast<size_t>(width) * height * bytes) < frames) {
			Debug(misc, 0, "{} is damaged", LOADING_PICTURES_FILE);
			break;
		}

		const uint8_t *pixel = &data[start];
		for (uint32_t frame = 0; frame < frames; frame++) {
			LoadingPicture picture{static_cast<int>(width), static_cast<int>(height)};
			picture.pixels.reserve(static_cast<size_t>(width) * height);
			for (uint32_t p = 0; p < width * height; p++, pixel += bytes) {
				picture.pixels.push_back(bytes == 4 ? Colour{pixel[0], pixel[1], pixel[2], pixel[3]} : Colour{pixel[0], pixel[0], pixel[0], pixel[1]});
			}
			switch (kind) {
				case 0: result.signs.push_back(std::move(picture)); break;
				case 1: result.train = std::move(picture); break;
				case 2: result.smoke.push_back(std::move(picture)); break;
				default: break; // Of a later version.
			}
		}
	}
	if (!known) Debug(misc, 0, "{} is damaged", LOADING_PICTURES_FILE);
	std::ranges::sort(result.signs, {}, &LoadingPicture::width);
	return result;
}

/**
 * Get the pictures. They are read when somebody needs them for the first time.
 * @return The pictures.
 */
static const LoadingPictures &GetLoadingPictures()
{
	static const LoadingPictures pictures = ReadLoadingPictures();
	return pictures;
}

/** Are the pictures of the train there, and can they be drawn? */
bool HasLoadingTrain()
{
	return BlitterFactory::GetCurrentBlitter()->GetScreenDepth() == 32 && GetLoadingPictures().train.width != 0;
}

/**
 * Get the sign.
 * @param width The most that it may be wide.
 * @param height The most that it may be high.
 * @return The largest one that fits, or \c nullptr.
 */
const LoadingPicture *GetLoadingSign(int width, int height)
{
	if (BlitterFactory::GetCurrentBlitter()->GetScreenDepth() != 32) return nullptr;

	const LoadingPicture *largest = nullptr;
	for (const LoadingPicture &sign : GetLoadingPictures().signs) {
		if (sign.width <= width && sign.height <= height) largest = &sign;
	}
	return largest;
}

/** Which pixels of a row or a column go into one pixel of a smaller or larger one, and how much of each. */
struct PixelMix {
	int first = 0;               ///< The first of them.
	std::vector<float> shares{}; ///< The share of each. All of them together are 1. There is none where the picture has ended.
};

/**
 * Find out how a row or a column gets another length. Every new pixel is mixed so that fine lines stay sharp (Lanczos).
 * @param from Its length.
 * @param start Where the part of it begins that is wanted.
 * @param length How long that part is.
 * @param to The new length.
 * @return For each new pixel, what goes into it.
 */
static std::vector<PixelMix> MixPixels(int from, double start, double length, int to)
{
	auto wave = [](double x) { return x == 0 ? 1.0 : std::sin(M_PI * x) / (M_PI * x); };

	std::vector<PixelMix> mixes(to);
	const double step = length / to;
	const double reach = 3 * std::max(step, 1.0);
	for (int i = 0; i < to; i++) {
		const double middle = start + (i + 0.5) * step;
		const int first = std::max(0, static_cast<int>(middle - reach + 0.5));
		const int last = std::min(from, static_cast<int>(middle + reach + 0.5));
		mixes[i].first = first;
		double sum = 0;
		for (int p = first; p < last; p++) {
			const double x = (p + 0.5 - middle) / std::max(step, 1.0);
			const double share = std::abs(x) < 3 ? wave(x) * wave(x / 3) : 0.0;
			mixes[i].shares.push_back(static_cast<float>(share));
			sum += share;
		}
		for (float &share : mixes[i].shares) share = static_cast<float>(share / sum);
	}
	return mixes;
}

/**
 * Get a picture in another size.
 * @param picture The picture.
 * @param width The new width.
 * @param height The new height.
 * @return The picture in that size.
 */
LoadingPicture ScalePicture(const LoadingPicture &picture, int width, int height)
{
	if (width == picture.width && height == picture.height) return picture;
	return ScalePicture(picture, width, height, {0, 0, static_cast<double>(picture.width), static_cast<double>(picture.height)});
}

/**
 * Get a part of a picture in another size.
 * @param picture The picture.
 * @param width The new width.
 * @param height The new height.
 * @param part The part.
 * @return That part of the picture in the new size.
 */
LoadingPicture ScalePicture(const LoadingPicture &picture, int width, int height, const PicturePart &part)
{
	LoadingPicture result{width, height};
	if (picture.width <= 0 || picture.height <= 0 || width <= 0 || height <= 0) return {};

	/* The colours count as much as they cover, otherwise the colour of what is not seen would come in at the edges. */
	using Pixel = std::array<float, 4>;
	std::vector<Pixel> rows(static_cast<size_t>(picture.width) * height, Pixel{});
	const std::vector<PixelMix> down = MixPixels(picture.height, part.top, part.height, height);
	for (int y = 0; y < height; y++) {
		Pixel *to = &rows[static_cast<size_t>(y) * picture.width];
		for (size_t i = 0; i < down[y].shares.size(); i++) {
			const float share = down[y].shares[i];
			const Colour *from = &picture.pixels[(down[y].first + i) * picture.width];
			for (int x = 0; x < picture.width; x++) {
				const float covers = share * from[x].a;
				to[x][0] += covers * from[x].r;
				to[x][1] += covers * from[x].g;
				to[x][2] += covers * from[x].b;
				to[x][3] += covers;
			}
		}
	}

	const std::vector<PixelMix> across = MixPixels(picture.width, part.left, part.width, width);
	result.pixels.reserve(static_cast<size_t>(width) * height);
	for (int y = 0; y < height; y++) {
		const Pixel *from = &rows[static_cast<size_t>(y) * picture.width];
		for (const PixelMix &mix : across) {
			Pixel sum{};
			for (size_t i = 0; i < mix.shares.size(); i++) {
				for (size_t c = 0; c < sum.size(); c++) sum[c] += mix.shares[i] * from[mix.first + i][c];
			}
			auto channel = [&sum](size_t c) { return static_cast<uint8_t>(Clamp(sum[c] / sum[3] + 0.5f, 0.0f, 255.0f)); };
			result.pixels.push_back(sum[3] < 0.5f ? Colour{0, 0, 0, 0} : Colour{channel(0), channel(1), channel(2), static_cast<uint8_t>(std::min(sum[3] + 0.5f, 255.0f))});
		}
	}
	return result;
}

/**
 * Get the train in the size it is drawn in. The few sizes that are in use are kept.
 * @param height Its height.
 * @return The train.
 */
static const LoadingPicture &GetTrain(int height)
{
	static std::map<int, LoadingPicture> trains;
	LoadingPicture &train = trains[height];
	if (const LoadingPicture &large = GetLoadingPictures().train; train.pixels.empty()) train = ScalePicture(large, RoundDivSU(large.width * height, large.height), height);
	return train;
}

/**
 * Get the smoke as it is now, in the size that goes with the train.
 * @param height Height of the train.
 * @return The smoke, or \c nullptr if there is none.
 */
static const LoadingPicture *GetSmoke(int height)
{
	const std::vector<LoadingPicture> &large = GetLoadingPictures().smoke;
	if (large.empty()) return nullptr;

	static std::map<int, std::vector<LoadingPicture>> smokes;
	std::vector<LoadingPicture> &smoke = smokes[height];
	smoke.resize(large.size());

	const auto now = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
	const size_t frame = static_cast<size_t>(now / TRAIN_INTERVAL.count()) % smoke.size();
	if (smoke[frame].pixels.empty()) smoke[frame] = ScalePicture(large[frame], RoundDivSU(large[frame].width * height, large[frame].height), height);
	return &smoke[frame];
}

/**
 * Get the height of the largest train that fits.
 * @param width The most that it may be long.
 * @param height The most that it may be high.
 * @return Its height in pixels, or 0 if there is no picture of it.
 */
int GetTrainHeight(int width, int height)
{
	const LoadingPicture &train = GetLoadingPictures().train;
	if (train.width == 0) return 0;
	return std::max(1, std::min(height, width * train.height / train.width));
}

/**
 * Move the train on. It starts and stops softly, and nobody has to wait for it at the end of its way.
 * @param progress Where it has to be, in thousandths of its way.
 * @return Where it is now.
 */
uint TrainMotion::MoveTo(uint progress)
{
	const auto now = std::chrono::steady_clock::now();
	const double seconds = std::min(std::chrono::duration<double>(now - this->last).count(), 0.2);
	this->last = now;

	progress = std::min(progress, 1000u);
	if (progress == 1000 || progress < this->position) { // It is there, or it begins anew.
		this->position = progress;
	} else {
		this->position += (progress - this->position) * (1 - std::exp(-seconds / 0.15));
	}
	return static_cast<uint>(this->position + 0.5);
}

/**
 * Get the room that the train and its smoke need above the bar.
 * @param train Height of the train.
 * @return Height in pixels.
 */
int GetTrainBarHeadroom(int train)
{
	return static_cast<int>(train * (1 - CHIMNEY_TOP + SMOKE_TOP)) + 1;
}

/**
 * Get the area that a bar with a train takes.
 * @param b The bar.
 * @return The area, all of which is drawn.
 */
Rect GetTrainBarArea(const TrainBar &b)
{
	return {b.bar.left, b.bar.top - GetTrainBarHeadroom(b.train), b.bar.right, b.bar.bottom};
}

/**
 * Lay a colour over another one.
 * @param under The one below, which nothing shines through.
 * @param over The one above.
 * @param cover How much of the pixel it covers, from 0 to 255.
 * @return What is seen.
 */
static inline Colour LayOver(Colour under, Colour over, uint cover)
{
	auto mix = [cover](uint a, uint b) { return static_cast<uint8_t>((a * (255 - cover) + b * cover + 127) / 255); };
	return {mix(under.r, over.r), mix(under.g, over.g), mix(under.b, over.b)};
}

/**
 * Draw one of the pictures.
 * @param picture The picture.
 * @param x Its left edge.
 * @param y Its upper edge.
 * @param ground What is behind it.
 */
void DrawLoadingPicture(const LoadingPicture &picture, int x, int y, Colour ground)
{
	std::vector<Colour> pixels;
	pixels.reserve(picture.pixels.size());
	for (Colour c : picture.pixels) pixels.push_back(LayOver(ground, c, c.a));
	DrawPixels(Rect{0, 0, picture.width - 1, picture.height - 1}.Translate(x, y), pixels);
}

/**
 * Draw a bar with a train on it. The train drives as far as the bar is filled.
 * @param dpi Where to draw.
 * @param b The bar.
 */
void DrawTrainBar(const DrawPixelInfo &dpi, const TrainBar &b)
{
	const Rect area = GetTrainBarArea(b);
	const int width = area.Width();
	const int height = area.Height();
	if (width <= 0 || height <= 0) return;

	/* It is made as if everything went from left to right, and turned round for languages that are written the other way. */
	const bool rtl = _current_text_dir == TD_RTL;
	const int bar_height = b.bar.Height();
	const int bar_top = b.bar.top - area.top;
	const double radius = bar_height / 2.0;
	const int front = static_cast<int>(static_cast<int64_t>(width) * std::min(b.progress, 1000u) / 1000);

	static std::vector<Colour> pixels;
	pixels.assign(static_cast<size_t>(width) * height, b.ground);

	/* How much is seen of what stands on the bar, from 0 to 255. Nothing stands beside the bar, so the train appears where the bar begins, wagon by wagon. */
	static std::vector<uint8_t> seen;
	auto appear = [&](double from, double to) {
		seen.resize(width);
		for (int x = 0; x < width; x++) seen[x] = static_cast<uint8_t>(255 * Clamp((x + 0.5 - from) / (to - from), 0.0, 1.0));
	};

	auto put = [&](const LoadingPicture &picture, int left, int top) {
		for (int y = std::max(0, -top); y < std::min(picture.height, height - top); y++) {
			const Colour *from = &picture.pixels[static_cast<size_t>(y) * picture.width];
			Colour *to = &pixels[static_cast<size_t>(top + y) * width];
			for (int x = std::max(0, -left); x < std::min(picture.width, width - left); x++) {
				if (from[x].a != 0) to[left + x] = LayOver(to[left + x], from[x], from[x].a * seen[left + x] / 255);
			}
		}
	};
	if (HasLoadingTrain()) {
		const LoadingPicture &train = GetTrain(b.train);
		if (const LoadingPicture *smoke = b.steam ? GetSmoke(b.train) : nullptr; smoke != nullptr) {
			appear(0, b.train * 1.5);
			put(*smoke, front - static_cast<int>(train.width * CHIMNEY_BACK + smoke->width * SMOKE_LEFT), bar_top - static_cast<int>(b.train * (1 - CHIMNEY_TOP) + smoke->height * SMOKE_TOP));
		}
		appear(radius, radius + b.train * 0.6);
		put(train, front - train.width, bar_top - b.train);
	}

	/* The bar, with smooth round ends: how much of a pixel lies in one that is this much narrower than the whole one, and that ends here. */
	auto cover = [&](int x, int y, double narrower, double end) -> uint {
		const double from_axis = std::hypot(x + 0.5 - Clamp(x + 0.5, radius, std::max(radius, end - radius)), y + 0.5 - radius);
		return static_cast<uint>(Clamp(radius - narrower - from_axis + 0.5, 0.0, 1.0) * 255);
	};
	const double end = std::max(bar_height, front);
	for (int y = 0; y < bar_height; y++) {
		const Colour fill = MixColours(FILL_TOP, FILL_END, static_cast<uint8_t>(y * 100 / bar_height));
		Colour *to = &pixels[static_cast<size_t>(bar_top + y) * width];
		for (int x = 0; x < width; x++) {
			Colour c = LayOver(to[x], b.frame, cover(x, y, 0, width));
			c = LayOver(c, b.empty, cover(x, y, b.line, width));
			to[x] = LayOver(c, fill, cover(x, y, b.line, end));
		}
	}

	if (rtl) {
		for (int y = 0; y < height; y++) std::reverse(pixels.begin() + static_cast<size_t>(y) * width, pixels.begin() + static_cast<size_t>(y + 1) * width);
	}
	if (b.above != nullptr) {
		seen.assign(width, 255);
		put(*b.above, b.above_at.x - area.left, b.above_at.y - area.top);
	}
	DrawPixels(area, pixels, &dpi);
}
