/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file large_picture.h Large pictures that lie over many squares, such as the ground of the land and the floor of an excavation. */

#ifndef LARGE_PICTURE_H
#define LARGE_PICTURE_H

#include <array>
#include <atomic>
#include <cmath>
#include <condition_variable>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <thread>
#include <vector>

#include "gfx_type.h"

/**
 * A picture that goes on without a seam at its edges, in six sizes, each half as large as the one before: as many as there are steps of zoom at which squares are drawn.
 * One that repeats with every so many squares along both axes of the map shows everything twice in a rectangle. Of such a picture only the left half is kept, and the next copy lies half its height lower.
 * It is read in the background. The largest size takes three quarters of the memory, so it is read only when somebody looks that closely.
 */
class LargePicture {
public:
	static constexpr uint SIZES = 6; ///< Number of sizes.

	/** One of the sizes. All places are those of the largest one. */
	struct Size {
		const Colour *pixels = nullptr; ///< Row by row.
		int width = 0; ///< Number of columns, a power of two.
		int height = 0; ///< Number of rows. A power of two in a picture that repeats from top to bottom.
		uint shift = 0; ///< How often it was halved.
		int drop = 0; ///< By how many rows every second copy is moved, when the picture repeats from left to right.

		/** The colour at a place. The picture repeats in both directions. */
		Colour Get(int x, int y) const { return this->pixels[this->GetStartOfRow(x >> this->shift, y >> this->shift) + ((x >> this->shift) & (this->width - 1))]; }

		/** The colour at a place between two rows, mixed of both. Where land rises or falls the rows of the picture do not meet those of the screen. */
		Colour GetBetween(int x, float y) const
		{
			const int at = static_cast<int>(std::floor(y * (256 >> this->shift))) - 128; // In 256ths of a row, counted from its middle.
			const int column = x >> this->shift, place = column & (this->width - 1);
			const Colour &a = this->pixels[this->GetStartOfRow(column, at >> 8) + place], &b = this->pixels[this->GetStartOfRow(column, (at >> 8) + 1) + place];
			const int part = at & 0xFF;
			auto mix = [part](uint8_t from, uint8_t to) { return static_cast<uint8_t>((from * (256 - part) + to * part) >> 8); };
			return Colour(mix(a.r, b.r), mix(a.g, b.g), mix(a.b, b.b), mix(a.a, b.a));
		}

		/** The colour in one of its rows, which the caller has counted. It repeats from left to right only. */
		Colour GetInRow(int x, int row) const { return this->pixels[size_t(row) * this->width + ((x >> this->shift) & (this->width - 1))]; }

	private:
		/** Where the pixels of a row begin, in the copy of the picture that a column belongs to. Both are counted without an end. */
		size_t GetStartOfRow(int column, int row) const { return size_t((row + ((column & this->width) != 0 ? this->drop : 0)) & (this->height - 1)) * this->width; }
	};

	using Sizes = std::array<std::vector<Colour>, SIZES>; ///< The pixels of each size.

	/** Describe one of the sizes of a picture. Its width, height and drop are those of the largest one. */
	static Size DescribeSize(const Sizes &sizes, int width, int height, int drop, uint zoom) { return {sizes[zoom].data(), width >> zoom, height >> zoom, zoom, drop >> zoom}; }

	explicit LargePicture(std::string_view file) : file(file) {}
	~LargePicture();

	void Prepare();
	bool IsThere();
	void Forget();
	Size GetSize(uint zoom);

private:
	/** How far the reading of some sizes is. */
	enum class State : uint8_t {
		Unread, ///< Nobody has asked for them.
		Reading, ///< They are being read.
		Ready, ///< They are there.
		Missing, ///< There is no such file, or it is damaged.
	};

	const std::string file; ///< Name of the file among the base graphics.
	std::mutex lock; ///< Held while the reading begins or ends.
	std::condition_variable ended; ///< Says that the reading has ended.
	std::thread reader; ///< Reads the file.
	std::atomic<State> smaller = State::Unread; ///< All sizes but the largest.
	std::atomic<State> largest = State::Unread; ///< The largest size.
	Sizes sizes; ///< The pixels of each size.
	int width = 0; ///< Number of columns of the largest size.
	int height = 0; ///< Number of its rows.
	int drop = 0; ///< By how many of its rows every second copy is moved.

	void Start(bool whole);
	bool Read(bool whole);
};

/** What is in the file of a large picture. */
struct UnpackedLargePicture {
	LargePicture::Sizes sizes; ///< The pixels of each size.
	int width = 0; ///< Number of columns of the largest size.
	int height = 0; ///< Number of its rows.
	int drop = 0; ///< By how many of its rows every second copy is moved.

	LargePicture::Size GetSize(uint zoom) const { return LargePicture::DescribeSize(this->sizes, this->width, this->height, this->drop, zoom); }
};

std::optional<UnpackedLargePicture> UnpackLargePicture(std::span<const uint8_t> data);

#endif /* LARGE_PICTURE_H */
