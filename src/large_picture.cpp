/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file large_picture.cpp Reads large pictures in the background. */

#include "stdafx.h"

#ifdef WITH_ZLIB
#	include <zlib.h>
#endif

#include "large_picture.h"
#include "fileio_func.h"
#include "gfx_func.h"
#include "thread.h"
#include "video/video_driver.hpp"

#include "safeguards.h"

/**
 * Turn the differences of a channel back into its values. Each value was written as the difference to what its neighbours let expect: the median of the one at its left, the one above, and the sum
 * of both less the one between them.
 * @param channel The channel, row by row.
 * @param width Number of columns.
 */
static void AddExpected(std::span<uint8_t> channel, size_t width)
{
	const std::vector<uint8_t> nothing(width);
	const uint8_t *above = nothing.data();
	for (uint8_t *row = channel.data(); row != channel.data() + channel.size(); row += width) {
		int left = 0, between = 0;
		for (size_t x = 0; x < width; x++) {
			const int up = above[x], low = std::min(left, up), high = std::max(left, up);
			left = row[x] = static_cast<uint8_t>(row[x] + (between >= high ? low : between <= low ? high : left + up - between));
			between = up;
		}
		above = row;
	}
}

/** Make a picture half as large, each pixel the average of four. */
static std::vector<Colour> Halve(const std::vector<Colour> &from, size_t width)
{
	std::vector<Colour> result;
	result.reserve(from.size() / 4);
	for (size_t row = 0; row < from.size(); row += 2 * width) {
		for (size_t x = 0; x < width; x += 2) {
			const Colour &a = from[row + x], &b = from[row + x + 1], &c = from[row + width + x], &d = from[row + width + x + 1];
			result.emplace_back((a.r + b.r + c.r + d.r + 2) / 4, (a.g + b.g + c.g + d.g + 2) / 4, (a.b + b.b + c.b + d.b + 2) / 4, (a.a + b.a + c.a + d.a + 2) / 4);
		}
	}
	return result;
}

/** Draw the colours of a picture nearer to their average, so that it does not flicker when it is seen from far away. */
static void Calm(std::vector<Colour> &pixels, int percent)
{
	if (percent >= 100 || pixels.empty()) return;
	uint64_t r = 0, g = 0, b = 0;
	for (const Colour &c : pixels) { r += c.r; g += c.g; b += c.b; }
	const int mr = static_cast<int>(r / pixels.size()), mg = static_cast<int>(g / pixels.size()), mb = static_cast<int>(b / pixels.size());
	for (Colour &c : pixels) {
		c.r = static_cast<uint8_t>(mr + (c.r - mr) * percent / 100);
		c.g = static_cast<uint8_t>(mg + (c.g - mg) * percent / 100);
		c.b = static_cast<uint8_t>(mb + (c.b - mb) * percent / 100);
	}
}

/**
 * Unpack a picture that together/ground/large.py has packed.
 * @param data The whole file.
 * @return All its sizes, or nothing if the file is damaged.
 */
std::optional<UnpackedLargePicture> UnpackLargePicture(std::span<const uint8_t> data)
{
	static constexpr std::string_view SIGN = "LARGE1";
	static constexpr size_t HEAD = 18;
	if (data.size() <= HEAD || !std::equal(SIGN.begin(), SIGN.end(), data.begin())) return std::nullopt;
	const int width = data[6] | data[7] << 8, height = data[8] | data[9] << 8, drop = data[10] | data[11] << 8;
	const size_t channels = data[12];
	const uint bits = data[13], stored = data[14]; // How many bits the last channel has, and how many sizes are in the file.
	if (width < 32 || height < 32 || width > 8192 || height > 8192 || (width & (width - 1)) != 0 || height % 32 != 0) return std::nullopt;
	if (drop != 0 && (drop != height / 2 || (height & (height - 1)) != 0 || drop % 32 != 0)) return std::nullopt;
	if (channels < 3 || channels > 4 || bits < 1 || bits > 8 || stored < 1 || stored > LargePicture::SIZES) return std::nullopt;

	size_t all = 0;
	for (uint i = 0; i < stored; i++) all += size_t(width >> i) * size_t(height >> i) * channels;
	std::vector<uint8_t> raw(all);
#ifdef WITH_ZLIB
	uLongf length = static_cast<uLongf>(all);
	if (uncompress(raw.data(), &length, data.data() + HEAD, static_cast<uLong>(data.size() - HEAD)) != Z_OK || length != all) return std::nullopt;
#else
	return std::nullopt;
#endif

	UnpackedLargePicture result{{}, width, height, drop};
	auto &sizes = result.sizes;
	uint8_t *at = raw.data();
	for (uint i = 0; i < stored; i++) {
		const size_t columns = width >> i, count = columns * size_t(height >> i);
		for (size_t k = 0; k < channels; k++) AddExpected({at + k * count, count}, columns);
		const uint8_t *green = at, *red = at + count, *blue = at + 2 * count, *last = at + 3 * count; // Red and blue are written as the difference to green.
		sizes[i].reserve(count);
		for (size_t n = 0; n < count; n++) {
			sizes[i].emplace_back(static_cast<uint8_t>(red[n] + green[n]), green[n], static_cast<uint8_t>(blue[n] + green[n]), channels == 4 ? static_cast<uint8_t>(last[n] * 255 / ((1 << bits) - 1)) : 255);
		}
		at += channels * count;
	}
	for (uint i = stored; i < LargePicture::SIZES; i++) sizes[i] = Halve(sizes[i - 1], width >> (i - 1));
	for (uint i = stored; i < LargePicture::SIZES; i++) if (i >= 3) Calm(sizes[i], data[15 + i - 3]);
	return result;
}

LargePicture::~LargePicture()
{
	if (this->reader.joinable()) this->reader.join();
}

/**
 * Read the file.
 * @param whole Whether the largest size is kept.
 */
bool LargePicture::Read(bool whole)
{
	size_t length = 0;
	auto f = FioFOpenFile(this->file, "rb", Subdirectory::Baseset, &length);
	if (!f.has_value()) return false;
	std::vector<uint8_t> data(length);
	if (fread(data.data(), 1, length, *f) != length) return false;
	auto read = UnpackLargePicture(data);
	if (!read.has_value()) return false;

	std::lock_guard guard(this->lock);
	if (whole) { // Somebody may look at the others right now.
		this->sizes[0] = std::move(read->sizes[0]);
	} else {
		this->width = read->width;
		this->height = read->height;
		this->drop = read->drop;
		for (uint i = 1; i < SIZES; i++) this->sizes[i] = std::move(read->sizes[i]);
	}
	return true;
}

/** Begin to read. The state says already that it is being read. */
void LargePicture::Start(bool whole)
{
	std::lock_guard guard(this->lock);
	if (this->reader.joinable()) this->reader.join(); // It has read the smaller sizes before, and is at its end.
	auto work = [this, whole]() {
		std::atomic<State> &state = whole ? this->largest : this->smaller;
		const State result = this->Read(whole) ? State::Ready : State::Missing;
		{
			std::lock_guard guard(this->lock);
			state.store(result, std::memory_order_release);
		}
		this->ended.notify_all();
		if (whole && result == State::Ready && VideoDriver::GetInstance() != nullptr) VideoDriver::GetInstance()->QueueOnMainThread(MarkWholeScreenDirty);
	};
	if (!StartNewThread(&this->reader, "ottd:picture", std::move(work))) (whole ? this->largest : this->smaller).store(State::Missing);
}

/** Begin to read the picture, if nobody has done so yet. */
void LargePicture::Prepare()
{
	State unread = State::Unread;
	if (this->smaller.load(std::memory_order_relaxed) == State::Unread && this->smaller.compare_exchange_strong(unread, State::Reading)) this->Start(false);
}

/** Is there such a picture? Waits until it has been read. */
bool LargePicture::IsThere()
{
	State state = this->smaller.load(std::memory_order_acquire);
	if (state == State::Ready || state == State::Missing) return state == State::Ready;
	this->Prepare();
	std::unique_lock guard(this->lock);
	this->ended.wait(guard, [this, &state]() { state = this->smaller.load(std::memory_order_acquire); return state != State::Reading; });
	return state == State::Ready;
}

/** Give its memory back. Nobody may be drawing. */
void LargePicture::Forget()
{
	if (this->reader.joinable()) this->reader.join();
	for (auto &size : this->sizes) size = {};
	this->smaller = State::Unread;
	this->largest = State::Unread;
}

/**
 * Get the picture for a step of zoom. Only if IsThere() has said so.
 * @param zoom The step, 0 for the nearest. Until the largest size is there, one gets the next one in its place.
 */
LargePicture::Size LargePicture::GetSize(uint zoom)
{
	zoom = std::min(zoom, SIZES - 1);
	if (zoom == 0 && this->largest.load(std::memory_order_acquire) != State::Ready) {
		State unread = State::Unread;
		if (this->largest.load(std::memory_order_relaxed) == State::Unread && this->largest.compare_exchange_strong(unread, State::Reading)) this->Start(true);
		zoom = 1;
	}
	return {this->sizes[zoom].data(), this->width >> zoom, this->height >> zoom, zoom, this->drop >> zoom};
}
