/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/**
 * @file painted_face_drawing.cpp Puts the painted faces of the managers together and draws them.
 *
 * All parts are painted on heads that look the same way, on a canvas of the same size. Every head has points: the eyes, the root and the end of the nose, the corners of the mouth, the ears, the outline of the skull, the neck.
 * A part knows on which head it was painted. When another one wears it, it is moved or bent until its points lie on those of the wearer. So glasses sit on every nose, and a collar closes around every neck.
 * The sizes that a player chooses move points of the head, and all parts follow. From the back to the front lie: the ground in the colour of the company, hair behind the head, the inside of the collar, the bare head with mouth, eyes,
 * nose and eyebrows, the clothes, the chin, the beard, the hair, the glasses, the hat.
 *
 * The pictures lie in a file of their own, each packed by itself. They are unpacked when a face needs them. A picture of a face that has been put together is kept, so that windows only have to copy it.
 * Nothing here has to do with the state of the game. All of it belongs to the thread that draws the windows.
 */

#include "stdafx.h"
#include "painted_face_drawing.h"
#include "blitter/factory.hpp"
#include "core/math_func.hpp"
#include "debug.h"
#include "fileio_func.h"
#include "light_look.h"
#include "loading_pictures.h"
#include "painted_face_parts.h"
#include "palette_func.h"
#include "settings_type.h"

#include <list>
#include <map>
#include <memory>

#if defined(WITH_LIBLZMA)
#	include <lzma.h>
#endif

#include "safeguards.h"

static constexpr std::string_view FACE_PICTURES_FILE = "painted_faces.dat"; ///< The file, made by together/faces/game_files.py.

static constexpr int CANVAS_WIDTH = 560;  ///< Width of the canvas on which everything is painted.
static constexpr int CANVAS_HEIGHT = 760; ///< Height of it.
static constexpr int MAP_STEP = 8;        ///< For every so many pixels of the canvas it is worked out how a part is bent there. In between it changes evenly.

/** The pixels of one part, as they were painted. */
struct PartPixels {
	int left = 0;   ///< Where its left edge lies on the canvas.
	int top = 0;    ///< Where its upper edge lies.
	int width = 0;  ///< Its width in pixels.
	int height = 0; ///< Its height in pixels.
	int values = 0; ///< How many values there are for a pixel: one or two, or red, green and blue, and then how much it covers.
	std::vector<uint8_t> data{}; ///< The values, pixel by pixel and row by row.
};

/** The file with all parts. */
class FacePictureFile {
	/** What the file says about a part, and the part itself, as long as it is needed. */
	struct Part {
		int left;       ///< Where its left edge lies on the canvas.
		int top;        ///< Where its upper edge lies.
		int width;      ///< Its width in pixels.
		int height;     ///< Its height in pixels.
		int values;     ///< How many values there are for a pixel.
		uint32_t start; ///< Where it begins in the file.
		uint32_t size;  ///< How long it is there.
		std::shared_ptr<const PartPixels> large{}; ///< The part as it was painted.
		std::shared_ptr<const PartPixels> small{}; ///< The part at half its size.
		uint32_t used = 0; ///< When it was needed last.
	};

	static constexpr size_t MOST_BYTES = 48 << 20; ///< So much may stay unpacked.

	std::vector<uint8_t> file{}; ///< What is in the file.
	std::vector<Part> parts{};   ///< The parts.
	size_t bytes = 0;            ///< How much is unpacked now.
	uint32_t time = 0;           ///< Counts whenever something is needed.

	void Read();
	PartPixels Unpack(const Part &part) const;
	void MakeRoom();

public:
	FacePictureFile() { this->Read(); }

	/** Can faces be drawn from it? */
	bool IsUsable() const { return !this->parts.empty(); }

	std::shared_ptr<const PartPixels> Get(uint16_t number, int scale);
	void Forget();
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

/** Read the file. If it is missing, damaged or of another version, no part is there. */
void FacePictureFile::Read()
{
#if defined(WITH_LIBLZMA)
	size_t size = 0;
	auto opened = FioFOpenFile(FACE_PICTURES_FILE, "rb", Subdirectory::Baseset, &size);
	if (!opened.has_value()) {
		Debug(misc, 0, "{} is missing: the managers have the faces of the original game", FACE_PICTURES_FILE);
		return;
	}

	this->file.resize(size);
	if (fread(this->file.data(), 1, size, *opened) != size) this->file.clear();

	static constexpr size_t HEAD = 12;
	static constexpr size_t ENTRY = 20;
	const uint8_t *data = this->file.data();
	const size_t count = this->file.size() < HEAD ? 0 : ReadNumber(&data[6], 2);
	const FacePictureFileInfo expected = GetFacePictureFileInfo();
	if (count != expected.count || this->file.size() < HEAD + count * ENTRY || std::string_view(reinterpret_cast<const char *>(data), 4) != "OTPF" || ReadNumber(&data[4], 2) != 1 ||
			ReadNumber(&data[8], 4) != expected.checksum || lzma_crc32(&data[HEAD], this->file.size() - HEAD, 0) != expected.checksum) {
		Debug(misc, 0, "{} is damaged or of another version: the managers have the faces of the original game", FACE_PICTURES_FILE);
		this->file = {};
		return;
	}

	this->parts.reserve(count);
	for (size_t i = 0; i < count; i++) {
		const uint8_t *entry = &data[HEAD + i * ENTRY];
		this->parts.push_back({
			static_cast<int16_t>(ReadNumber(&entry[0], 2)), static_cast<int16_t>(ReadNumber(&entry[2], 2)),
			static_cast<int>(ReadNumber(&entry[4], 2)), static_cast<int>(ReadNumber(&entry[6], 2)), entry[8],
			ReadNumber(&entry[12], 4), ReadNumber(&entry[16], 4),
		});
	}
#else
	Debug(misc, 0, "This program cannot unpack {}: the managers have the faces of the original game", FACE_PICTURES_FILE);
#endif
}

/**
 * Unpack a part.
 * @param part What the file says about it.
 * @return Its pixels.
 */
PartPixels FacePictureFile::Unpack(const Part &part) const
{
	PartPixels result{part.left, part.top, part.width, part.height, part.values};
	const size_t pixels = static_cast<size_t>(part.width) * part.height;
	std::vector<uint8_t> planes(pixels * part.values);
	result.data.resize(planes.size());

#if defined(WITH_LIBLZMA)
	uint64_t memory = UINT64_C(64) << 20;
	size_t read = 0;
	size_t written = 0;
	if (lzma_stream_buffer_decode(&memory, 0, nullptr, &this->file[part.start], &read, part.size, planes.data(), &written, planes.size()) != LZMA_OK) return result;
#endif

	/* Every value is the difference to what its neighbours at the left and above let expect. */
	for (int plane = 0; plane < part.values; plane++) {
		uint8_t *row = &planes[pixels * plane];
		for (int y = 0; y < part.height; y++, row += part.width) {
			const uint8_t *above = row - part.width;
			for (int x = 0; x < part.width; x++) {
				int expected;
				if (y == 0) {
					expected = x == 0 ? 0 : row[x - 1];
				} else if (x == 0) {
					expected = above[0];
				} else {
					const int a = row[x - 1];
					const int b = above[x];
					const int c = above[x - 1];
					expected = c >= std::max(a, b) ? std::min(a, b) : c <= std::min(a, b) ? std::max(a, b) : a + b - c;
				}
				row[x] += expected;
			}
		}
	}

	/* Red and blue are kept as differences to green, and how much a pixel covers comes first. */
	if (part.values < 3) {
		for (size_t i = 0; i < pixels; i++) {
			for (int v = 0; v < part.values; v++) result.data[i * part.values + v] = planes[pixels * v + i];
		}
	} else {
		const size_t green = part.values == 4 ? pixels : 0;
		for (size_t i = 0; i < pixels; i++) {
			uint8_t *to = &result.data[i * part.values];
			const uint8_t g = planes[green + i];
			to[0] = planes[green + pixels + i] + g;
			to[1] = g;
			to[2] = planes[green + 2 * pixels + i] + g;
			if (part.values == 4) to[3] = planes[i];
		}
	}
	return result;
}

/**
 * Get a part at half its size, for small pictures of faces.
 * @param large The part.
 * @return The part at half its size. It lies at the same place of the canvas.
 */
static PartPixels GetHalved(const PartPixels &large)
{
	PartPixels small{large.left, large.top, CeilDiv(large.width, 2), CeilDiv(large.height, 2), large.values};
	small.data.resize(static_cast<size_t>(small.width) * small.height * small.values);
	uint8_t *to = small.data.data();
	for (int y = 0; y < small.height; y++) {
		for (int x = 0; x < small.width; x++, to += small.values) {
			std::array<uint, 4> sums{};
			for (int i = 0; i < 4; i++) {
				const int from_x = 2 * x + (i & 1);
				const int from_y = 2 * y + (i >> 1);
				if (from_x >= large.width || from_y >= large.height) continue;
				const uint8_t *from = &large.data[(static_cast<size_t>(from_y) * large.width + from_x) * large.values];
				/* A colour counts as much as it covers. */
				const uint weight = large.values == 4 ? from[3] : 1;
				for (int v = 0; v < std::min(large.values, 3); v++) sums[v] += from[v] * weight;
				sums[3] += weight;
			}
			if (large.values == 4) {
				if (sums[3] == 0) continue;
				for (int v = 0; v < 3; v++) to[v] = (sums[v] + sums[3] / 2) / sums[3];
				to[3] = (sums[3] + 2) / 4;
			} else {
				for (int v = 0; v < large.values; v++) to[v] = (sums[v] + 2) / 4;
			}
		}
	}
	return small;
}

/** Let go of what has not been needed for the longest time, if there is too much. */
void FacePictureFile::MakeRoom()
{
	while (this->bytes > MOST_BYTES) {
		Part *oldest = nullptr;
		for (Part &part : this->parts) {
			if ((part.large != nullptr || part.small != nullptr) && (oldest == nullptr || part.used < oldest->used)) oldest = &part;
		}
		if (oldest == nullptr) return;
		for (auto *pixels : {&oldest->large, &oldest->small}) {
			if (*pixels == nullptr) continue;
			this->bytes -= (*pixels)->data.size();
			pixels->reset();
		}
	}
}

/**
 * Get a part.
 * @param number Its number in the file.
 * @param scale 1 for the part as it was painted, 2 for half its size.
 * @return The part.
 */
std::shared_ptr<const PartPixels> FacePictureFile::Get(uint16_t number, int scale)
{
	Part &part = this->parts[number];
	part.used = ++this->time;
	std::shared_ptr<const PartPixels> &wanted = scale == 1 ? part.large : part.small;
	if (wanted == nullptr) {
		std::shared_ptr<const PartPixels> large = part.large != nullptr ? part.large : std::make_shared<PartPixels>(this->Unpack(part));
		wanted = scale == 1 ? large : std::make_shared<PartPixels>(GetHalved(*large));
		this->bytes += wanted->data.size();
	}
	std::shared_ptr<const PartPixels> result = wanted;
	this->MakeRoom();
	return result;
}

/** Let go of everything that is unpacked. */
void FacePictureFile::Forget()
{
	for (Part &part : this->parts) {
		part.large.reset();
		part.small.reset();
	}
	this->bytes = 0;
}

/**
 * Get the file with the parts. It is read when somebody needs it for the first time.
 * @return The file.
 */
static FacePictureFile &GetFacePictureFile()
{
	static FacePictureFile file;
	return file;
}

/** A move, a turn and a change of size: x' = a * x - b * y + c, y' = b * x + a * y + d. */
struct Placing {
	double a = 1; ///< How large, along the axes.
	double b = 0; ///< How far turned.
	double c = 0; ///< How far to the right.
	double d = 0; ///< How far down.

	/** Where a place comes to lie. */
	FacePosition operator()(FacePosition p) const { return {this->a * p.x - this->b * p.y + this->c, this->b * p.x + this->a * p.y + this->d}; }

	/** Get the way back. */
	Placing GetReverse() const
	{
		const double q = this->a * this->a + this->b * this->b;
		return {this->a / q, -this->b / q, -(this->a * this->c + this->b * this->d) / q, (this->b * this->c - this->a * this->d) / q};
	}
};

/** Get the middle of some places. */
static FacePosition GetMiddle(std::span<const FacePosition> places)
{
	FacePosition sum;
	for (const FacePosition &p : places) {
		sum.x += p.x;
		sum.y += p.y;
	}
	return {sum.x / places.size(), sum.y / places.size()};
}

/**
 * Find out how to move, turn and scale some places so that they come to lie as near as possible to others.
 * @param from The places.
 * @param to Where each of them should lie.
 * @return The best way.
 */
static Placing FindPlacing(std::span<const FacePosition> from, std::span<const FacePosition> to)
{
	const FacePosition f = GetMiddle(from);
	const FacePosition t = GetMiddle(to);
	double a = 0;
	double b = 0;
	double q = 0;
	for (size_t i = 0; i < from.size(); i++) {
		const double x = from[i].x - f.x;
		const double y = from[i].y - f.y;
		const double u = to[i].x - t.x;
		const double v = to[i].y - t.y;
		a += x * u + y * v;
		b += x * v - y * u;
		q += x * x + y * y;
	}
	if (q < 1) {
		a = 1;
		b = 0;
	} else {
		a /= q;
		b /= q;
	}
	return {a, b, t.x - a * f.x + b * f.y, t.y - b * f.x - a * f.y};
}

/** A thin sheet that is held at some places and bends evenly between them. */
class BentSheet {
	static constexpr double UNIT = 200; ///< Lengths are counted in this, which keeps the numbers small.

	std::vector<FacePosition> held{};   ///< Where it is held.
	std::vector<FacePosition> weights{}; ///< How much each of these places pulls, and then the even part.

	/** How a place pulls at a distance, whose square is given. */
	static double Pull(double square) { return square > 0 ? 0.5 * square * std::log(square) : 0; }

public:
	/**
	 * Hold a sheet.
	 * @param from The places where it is held.
	 * @param to What lies there.
	 * @param softness How much it may give at these places.
	 */
	BentSheet(std::span<const FacePosition> from, std::span<const FacePosition> to, double softness)
	{
		assert(from.size() == to.size());
		const size_t n = from.size();
		const size_t size = n + 3;
		for (const FacePosition &p : from) this->held.push_back({p.x / UNIT, p.y / UNIT});

		std::vector<std::vector<double>> rows(size, std::vector<double>(size + 2));
		for (size_t i = 0; i < n; i++) {
			const FacePosition &p = this->held[i];
			for (size_t j = 0; j < n; j++) {
				const double x = p.x - this->held[j].x;
				const double y = p.y - this->held[j].y;
				rows[i][j] = Pull(x * x + y * y);
			}
			rows[i][i] += softness;
			rows[i][n] = rows[n][i] = 1;
			rows[i][n + 1] = rows[n + 1][i] = p.x;
			rows[i][n + 2] = rows[n + 2][i] = p.y;
			rows[i][size] = to[i].x;
			rows[i][size + 1] = to[i].y;
		}

		for (size_t i = 0; i < size; i++) {
			size_t best = i;
			for (size_t j = i + 1; j < size; j++) {
				if (std::abs(rows[j][i]) > std::abs(rows[best][i])) best = j;
			}
			std::swap(rows[i], rows[best]);
			for (size_t j = 0; j < size; j++) {
				if (j == i) continue;
				const double f = rows[j][i] / rows[i][i];
				if (f == 0) continue;
				for (size_t k = i; k < size + 2; k++) rows[j][k] -= f * rows[i][k];
			}
		}
		for (size_t i = 0; i < size; i++) this->weights.push_back({rows[i][size] / rows[i][i], rows[i][size + 1] / rows[i][i]});
	}

	/** What lies at a place. */
	FacePosition operator()(FacePosition p) const
	{
		const size_t n = this->held.size();
		const double x = p.x / UNIT;
		const double y = p.y / UNIT;
		FacePosition result{
			this->weights[n].x + this->weights[n + 1].x * x + this->weights[n + 2].x * y,
			this->weights[n].y + this->weights[n + 1].y * x + this->weights[n + 2].y * y,
		};
		for (size_t i = 0; i < n; i++) {
			const double dx = x - this->held[i].x;
			const double dy = y - this->held[i].y;
			const double pull = Pull(dx * dx + dy * dy);
			result.x += this->weights[i].x * pull;
			result.y += this->weights[i].y * pull;
		}
		return result;
	}
};

/** Says for every place of the canvas where in a part its colour lies. */
class PartMap {
public:
	static constexpr int COLUMNS = CeilDiv(CANVAS_WIDTH, MAP_STEP) + 2; ///< How many places it knows from left to right.
	static constexpr int ROWS = CeilDiv(CANVAS_HEIGHT, MAP_STEP) + 2;   ///< How many places it knows from top to bottom.

	/** A place in the part. */
	struct Place {
		float x; ///< From the left edge of the canvas on which it was painted.
		float y; ///< From its upper edge.
	};

	std::vector<Place> places{}; ///< The places, row by row.

	/**
	 * Make a map.
	 * @param where Says where a place of the canvas lies in the part.
	 */
	template <typename Where>
	explicit PartMap(const Where &where)
	{
		this->places.reserve(COLUMNS * ROWS);
		for (int row = 0; row < ROWS; row++) {
			for (int column = 0; column < COLUMNS; column++) {
				const FacePosition p = where(FacePosition{static_cast<double>(column * MAP_STEP), static_cast<double>(row * MAP_STEP)});
				this->places.push_back({static_cast<float>(p.x), static_cast<float>(p.y)});
			}
		}
	}

	/**
	 * Get the place for a pixel of the face.
	 * @param x The pixel, from left to right.
	 * @param y The pixel, from top to bottom.
	 * @param scale 1 for a face in full size, 2 for one of half the size.
	 */
	Place Get(int x, int y, int scale) const
	{
		const float column = static_cast<float>(x * scale) / MAP_STEP;
		const float row = static_cast<float>(y * scale) / MAP_STEP;
		const int left = static_cast<int>(column);
		const int top = static_cast<int>(row);
		const float u = column - left;
		const float v = row - top;
		const Place *p = &this->places[top * COLUMNS + left];
		auto mix = [&](float Place::*axis) { return (p[0].*axis * (1 - u) + p[1].*axis * u) * (1 - v) + (p[COLUMNS].*axis * (1 - u) + p[COLUMNS + 1].*axis * u) * v; };
		return {mix(&Place::x), mix(&Place::y)};
	}
};

/** A part of the canvas in which there is something, in pixels of the face. */
struct LayerArea {
	int left = 0;   ///< Its left edge.
	int top = 0;    ///< Its upper edge.
	int width = 0;  ///< Its width.
	int height = 0; ///< Its height.
};

/**
 * Something that lies on the canvas.
 * @tparam N How many values there are for a pixel: 4 for colours, which are multiplied with how much they cover, and then that itself. 1 or 2 for something that covers more or less.
 */
template <int N>
struct Layer : LayerArea {
	using Pixel = std::array<uint8_t, N>; ///< The values of a pixel.

	std::vector<Pixel> pixels{}; ///< The pixels, row by row.

	Layer() = default;
	explicit Layer(const LayerArea &area) : LayerArea(area), pixels(static_cast<size_t>(area.width) * area.height) {}

	/** Get the first pixel of a row. */
	Pixel *Row(int y) { return &this->pixels[static_cast<size_t>(y - this->top) * this->width]; }
	const Pixel *Row(int y) const { return &this->pixels[static_cast<size_t>(y - this->top) * this->width]; }

	/** Get a pixel, wherever it is. */
	Pixel Get(int x, int y) const
	{
		if (!IsInsideBS(x, this->left, this->width) || !IsInsideBS(y, this->top, this->height)) return {};
		return this->Row(y)[x - this->left];
	}
};

using ColourLayer = Layer<4>; ///< Colours.
using CoverLayer = Layer<1>;  ///< How much something covers.

/**
 * Find out where a part lies on the canvas.
 * @param part The part.
 * @param map How it is bent.
 * @param scale 1 for a face in full size, 2 for one of half the size.
 * @param[out] cells Which cells of the map have something of the part, row by row.
 * @return The area that they take.
 */
static LayerArea FindPartArea(const PartPixels &part, const PartMap &map, int scale, std::vector<bool> &cells)
{
	static constexpr int COLUMNS = CANVAS_WIDTH / MAP_STEP;
	static constexpr int ROWS = CANVAS_HEIGHT / MAP_STEP;
	const float reach = static_cast<float>(scale) + 0.5f; // A pixel at the edge still shines into its neighbour.
	const float left = part.left - reach;
	const float top = part.top - reach;
	const float right = part.left + part.width * scale + reach;
	const float bottom = part.top + part.height * scale + reach;

	cells.assign(COLUMNS * ROWS, false);
	int first_column = COLUMNS;
	int last_column = -1;
	int first_row = ROWS;
	int last_row = -1;
	for (int row = 0; row < ROWS; row++) {
		for (int column = 0; column < COLUMNS; column++) {
			const PartMap::Place *p = &map.places[row * PartMap::COLUMNS + column];
			const PartMap::Place corners[] = {p[0], p[1], p[PartMap::COLUMNS], p[PartMap::COLUMNS + 1]};
			const auto [least_x, most_x] = std::ranges::minmax(corners, {}, &PartMap::Place::x);
			const auto [least_y, most_y] = std::ranges::minmax(corners, {}, &PartMap::Place::y);
			if (most_x.x < left || least_x.x > right || most_y.y < top || least_y.y > bottom) continue;
			cells[row * COLUMNS + column] = true;
			first_column = std::min(first_column, column);
			last_column = std::max(last_column, column);
			first_row = std::min(first_row, row);
			last_row = std::max(last_row, row);
		}
	}
	if (last_column < 0) return {};

	const int cell = MAP_STEP / scale;
	return {first_column * cell, first_row * cell, (last_column - first_column + 1) * cell, (last_row - first_row + 1) * cell};
}

/**
 * Lay a part on the canvas.
 * @tparam N How many values of it are wanted.
 * @param part The part.
 * @param map How it is bent.
 * @param scale 1 for a face in full size, 2 for one of half the size, for which the part has half its size, too.
 * @return What lies on the canvas.
 */
template <int N>
static Layer<N> LayPart(const PartPixels &part, const PartMap &map, int scale)
{
	static std::vector<bool> cells;
	Layer<N> result{FindPartArea(part, map, scale, cells)};
	if (result.pixels.empty()) return result;
	assert(part.values == N);

	const int cell = MAP_STEP / scale;
	const size_t stride = static_cast<size_t>(part.width) * N;
	for (int top = result.top; top < result.top + result.height; top += cell) {
		for (int left = result.left; left < result.left + result.width; left += cell) {
			const int column = left / cell;
			const int row = top / cell;
			if (!cells[row * (CANVAS_WIDTH / MAP_STEP) + column]) continue;

			const PartMap::Place *p = &map.places[row * PartMap::COLUMNS + column];
			for (int y = 0; y < cell; y++) {
				const float v = static_cast<float>(y) / cell;
				float from_x = p[0].x * (1 - v) + p[PartMap::COLUMNS].x * v;
				float from_y = p[0].y * (1 - v) + p[PartMap::COLUMNS].y * v;
				const float step_x = (p[1].x * (1 - v) + p[PartMap::COLUMNS + 1].x * v - from_x) / cell / scale;
				const float step_y = (p[1].y * (1 - v) + p[PartMap::COLUMNS + 1].y * v - from_y) / cell / scale;
				from_x = (from_x - part.left) / scale;
				from_y = (from_y - part.top) / scale;

				typename Layer<N>::Pixel *to = &result.Row(top + y)[left - result.left];
				for (int x = 0; x < cell; x++, to++, from_x += step_x, from_y += step_y) {
					if (from_x <= -1 || from_y <= -1 || from_x >= part.width || from_y >= part.height) continue;

					/* Four pixels of the part shine into this one. */
					const int at_x = static_cast<int>(from_x + 1) - 1;
					const int at_y = static_cast<int>(from_y + 1) - 1;
					const float u = from_x - at_x;
					const float w = from_y - at_y;
					const float shares[] = {(1 - u) * (1 - w), u * (1 - w), (1 - u) * w, u * w};
					std::array<float, N> sum{};
					for (int i = 0; i < 4; i++) {
						const int near_x = at_x + (i & 1);
						const int near_y = at_y + (i >> 1);
						if (near_x < 0 || near_y < 0 || near_x >= part.width || near_y >= part.height) continue;
						const uint8_t *from = &part.data[near_y * stride + near_x * N];
						if constexpr (N == 4) {
							const float covers = shares[i] * from[3];
							sum[0] += from[0] * covers;
							sum[1] += from[1] * covers;
							sum[2] += from[2] * covers;
							sum[3] += covers;
						} else {
							for (int n = 0; n < N; n++) sum[n] += from[n] * shares[i];
						}
					}
					if constexpr (N == 4) {
						if (sum[3] < 0.5f) continue;
						for (int n = 0; n < 3; n++) (*to)[n] = static_cast<uint8_t>(sum[n] / 255 + 0.5f);
						(*to)[3] = static_cast<uint8_t>(sum[3] + 0.5f);
					} else {
						for (int n = 0; n < N; n++) (*to)[n] = static_cast<uint8_t>(sum[n] + 0.5f);
					}
				}
			}
		}
	}
	return result;
}

/**
 * Lay something over what is there.
 * @param below What is there, on the whole canvas.
 * @param layer What comes over it.
 * @param share How much of each pixel comes over it, from 0 to 1. It is asked with the place of the pixel.
 */
template <typename Share>
static void LayOver(ColourLayer &below, const ColourLayer &layer, const Share &share)
{
	for (int y = layer.top; y < layer.top + layer.height; y++) {
		const ColourLayer::Pixel *from = layer.Row(y);
		ColourLayer::Pixel *to = &below.Row(y)[layer.left];
		for (int x = 0; x < layer.width; x++, from++, to++) {
			if ((*from)[3] == 0) continue;
			const float k = share(layer.left + x, y);
			if (k <= 0) continue;
			const float rest = 1 - (*from)[3] * k / 255;
			for (int i = 0; i < 4; i++) (*to)[i] = static_cast<uint8_t>((*to)[i] * rest + (*from)[i] * k + 0.5f);
		}
	}
}

/**
 * Lay something over what is there.
 * @param below What is there, on the whole canvas.
 * @param layer What comes over it.
 */
static void LayOver(ColourLayer &below, const ColourLayer &layer)
{
	for (int y = layer.top; y < layer.top + layer.height; y++) {
		const ColourLayer::Pixel *from = layer.Row(y);
		ColourLayer::Pixel *to = &below.Row(y)[layer.left];
		for (int x = 0; x < layer.width; x++, from++, to++) {
			const uint covers = (*from)[3];
			if (covers == 0) continue;
			if (covers == 255) {
				*to = *from;
				continue;
			}
			for (int i = 0; i < 4; i++) (*to)[i] = std::min(255u, (*from)[i] + ((*to)[i] * (255 - covers) + 127) / 255);
		}
	}
}

/**
 * Take something away.
 * @param layer What loses something.
 * @param away How much of each pixel goes.
 */
static void TakeAway(ColourLayer &layer, const CoverLayer &away)
{
	for (int y = std::max(layer.top, away.top); y < std::min(layer.top + layer.height, away.top + away.height); y++) {
		const int first = std::max(layer.left, away.left);
		const int last = std::min(layer.left + layer.width, away.left + away.width);
		const CoverLayer::Pixel *from = &away.Row(y)[first - away.left];
		ColourLayer::Pixel *to = &layer.Row(y)[first - layer.left];
		for (int x = first; x < last; x++, from++, to++) {
			if ((*from)[0] == 0) continue;
			const uint stays = 255 - (*from)[0];
			for (uint8_t &value : *to) value = (value * stays + 127) / 255;
		}
	}
}

/**
 * Give hair a colour. What is of middle brightness gets the middle colour, whether the hair is white or black.
 * @param layer The hair.
 * @param colour The colour.
 * @param light How dark and how light the hair is, and its middle.
 */
static void DyeHair(ColourLayer &layer, const FaceHairColour &colour, const std::array<float, 3> &light)
{
	std::array<std::array<float, 3>, 256> shades;
	for (int i = 0; i < 256; i++) {
		const float place = i / 255.0f * 2;
		const int first = std::min(static_cast<int>(place), 1);
		const Colour &a = colour.ramp[first];
		const Colour &b = colour.ramp[first + 1];
		auto mix = [&](uint8_t from, uint8_t to) { return from + (to - from) * (place - first); };
		shades[i] = {mix(a.r, b.r), mix(a.g, b.g), mix(a.b, b.b)};
	}

	for (ColourLayer::Pixel &pixel : layer.pixels) {
		const float covers = pixel[3];
		if (covers == 0) continue;
		const float brightness = (pixel[0] * 0.3f + pixel[1] * 0.55f + pixel[2] * 0.15f) / covers;
		const float place = brightness < light[1] ? 0.45f * (brightness - light[0]) / (light[1] - light[0]) : 0.45f + 0.55f * (brightness - light[1]) / (light[2] - light[1]);
		const std::array<float, 3> &shade = shades[static_cast<int>(Clamp(place, 0.0f, 1.0f) * 255)];
		for (int i = 0; i < 3; i++) pixel[i] = static_cast<uint8_t>(shade[i] * covers / 255 + 0.5f);
	}
}

/** The points that a part hangs on. */
struct Hanging {
	std::span<const FacePoint> size{}; ///< These say how large it becomes, and how it is turned.
	std::span<const FacePoint> on{};   ///< These say where it lies.
	std::span<const FacePoint> bent{}; ///< These come to lie exactly on those of the wearer. The rest is stretched.
};

static constexpr FacePoint _both_eyes[] = {FacePoint::Eye1, FacePoint::Eye2};
static constexpr FacePoint _nose_points[] = {FacePoint::Root, FacePoint::Nose};
static constexpr FacePoint _face_points[] = {FacePoint::Eye1, FacePoint::Eye2, FacePoint::Nose, FacePoint::Chin};
static constexpr FacePoint _mouth_point[] = {FacePoint::Mouth};
static constexpr FacePoint _beard_points[] = {FacePoint::Nose, FacePoint::Mouth};
static constexpr FacePoint _jaw_points[] = {FacePoint::Chin, FacePoint::Jaw1, FacePoint::Jaw2, FacePoint::JawEar};
static constexpr FacePoint _neck_points[] = {FacePoint::NeckLeft, FacePoint::NeckRight, FacePoint::Pit, FacePoint::NeckLeft2, FacePoint::NeckRight2};
static constexpr FacePoint _hair_points[] = {
	FacePoint::SkullMinus70, FacePoint::SkullMinus50, FacePoint::SkullMinus30, FacePoint::SkullMinus10, FacePoint::Skull10, FacePoint::Skull30, FacePoint::Skull48,
	FacePoint::EarTop, FacePoint::EarBack, FacePoint::EarLow, FacePoint::Temple1, FacePoint::Temple2, FacePoint::Forehead, FacePoint::Cheek1, FacePoint::Cheek2, FacePoint::Nape,
};
static constexpr FacePoint _ear_top[] = {FacePoint::EarTop};
static constexpr FacePoint _ear_low[] = {FacePoint::EarLow};
static constexpr FacePoint _head_sides[] = {FacePoint::SkullMinus70, FacePoint::Skull65}; ///< So a hat is as wide as the head.

static constexpr Hanging HANGING_EYES{_both_eyes, _both_eyes};
static constexpr Hanging HANGING_NOSE{_nose_points, _nose_points};
static constexpr Hanging HANGING_MOUTH{_face_points, _mouth_point};
static constexpr Hanging HANGING_MOUSTACHE{_face_points, _beard_points};
static constexpr Hanging HANGING_BEARD{_face_points, _beard_points, _jaw_points};
static constexpr Hanging HANGING_CLOTHES{{}, {}, _neck_points};
static constexpr Hanging HANGING_HAIR{{}, {}, _hair_points};
static constexpr Hanging HANGING_GLASSES{_both_eyes, _both_eyes, _ear_top};
static constexpr Hanging HANGING_HAT{_head_sides, _head_sides};
static constexpr Hanging HANGING_JEWEL{_both_eyes, _ear_low};

/** Get some points of a head. */
static std::vector<FacePosition> GetPoints(const FacePoints &head, std::span<const FacePoint> points)
{
	std::vector<FacePosition> result;
	for (FacePoint point : points) result.push_back(head[point]);
	return result;
}

/**
 * Find out how a part has to be moved, turned and scaled for another head.
 * @param hanging What it hangs on.
 * @param from The head on which it was painted.
 * @param to The head that wears it.
 * @return The way from the one to the other.
 */
static Placing GetPlacing(const Hanging &hanging, const FacePoints &from, const FacePoints &to)
{
	Placing result = FindPlacing(GetPoints(from, hanging.size), GetPoints(to, hanging.size));
	std::vector<FacePosition> on = GetPoints(from, hanging.on);
	for (FacePosition &p : on) p = result(p);
	const FacePosition is = GetMiddle(on);
	const FacePosition should_be = GetMiddle(GetPoints(to, hanging.on));
	result.c += should_be.x - is.x;
	result.d += should_be.y - is.y;
	return result;
}

/**
 * Find out how a part has to be bent for another head.
 * @param hanging What it hangs on.
 * @param from The head on which it was painted.
 * @param to The head that wears it.
 * @param hold Points of its own that lie beside points of the head.
 * @return Where in the part the colours of the face lie.
 */
static PartMap MakePartMap(const Hanging &hanging, const FacePoints &from, const FacePoints &to, std::span<const FaceHold> hold = {})
{
	Placing placing;
	if (!hanging.size.empty()) placing = GetPlacing(hanging, from, to);
	if (hanging.bent.empty()) return PartMap(placing.GetReverse());

	std::vector<FacePosition> held; // Places on the face ...
	std::vector<FacePosition> what; // ... and what of the part lies there.
	auto keep = [&](double x, double y) { // This place keeps its shape, such as the rims of glasses.
		what.push_back({x, y});
		held.push_back(placing(what.back()));
	};
	auto stay = [&](double x, double y) { // This place does not move, such as the shoulders at the edge of the picture.
		what.push_back({x, y});
		held.push_back(what.back());
	};

	if (&hanging == &HANGING_GLASSES) {
		for (FacePoint eye : _both_eyes) {
			for (int y : {-40, 44}) {
				for (int x : {-48, 46}) keep(from[eye].x + x, from[eye].y + y);
			}
		}
	} else if (&hanging == &HANGING_BEARD) {
		keep(from[FacePoint::Mouth1].x - 24, from[FacePoint::Nose].y);
		keep(from[FacePoint::Mouth2].x + 24, from[FacePoint::Nose].y);
		keep(from[FacePoint::Mouth1].x - 20, from[FacePoint::Lip].y);
		keep(from[FacePoint::Mouth2].x + 20, from[FacePoint::Lip].y);
		keep(from[FacePoint::Mouth].x, from[FacePoint::Mouth].y);
	}

	/* The upper point at the far side of the neck counts only if the chin covers it on neither head. */
	auto is_neck_seen = [](const FacePoints &head) { return head[FacePoint::NeckRight].y - head[FacePoint::NeckRight2].y > 22; };
	for (FacePoint point : hanging.bent) {
		if (point == FacePoint::NeckRight && !hold.empty()) continue;
		if (point == FacePoint::NeckRight2 && (!hold.empty() || !is_neck_seen(from) || !is_neck_seen(to))) continue;
		held.push_back(to[point]);
		what.push_back(from[point]);
	}
	for (const FaceHold &h : hold) {
		held.push_back({to[h.to].x + h.offset.x, to[h.to].y + h.offset.y});
		what.push_back(h.at);
	}
	if (&hanging == &HANGING_CLOTHES) {
		static constexpr double W = CANVAS_WIDTH;
		static constexpr double H = CANVAS_HEIGHT;
		for (double x : {0.0, W * 0.25, W * 0.75, W - 1}) stay(x, H - 1);
		stay(0, H - 90);
		stay(W - 1, H - 70);
	}
	return PartMap(BentSheet(held, what, 0.002));
}

/**
 * Find out how eyebrows have to be bent for another head. They follow the line of its own eyebrows and keep their thickness.
 * @param from The points along both eyebrows as they were painted.
 * @param to Where they have to lie.
 * @return Where in the picture of the eyebrows the colours of the face lie.
 */
static PartMap MakeBrowMap(const std::array<FacePosition, 12> &from, const std::array<FacePosition, 12> &to)
{
	static constexpr int POINTS = 6; // Along each of both.
	static constexpr double HALF = 13; // As far as this from its line, an eyebrow is held.
	auto length = [](const std::array<FacePosition, 12> &points, int first) {
		double sum = 0;
		for (int i = first + 1; i < first + POINTS; i++) sum += std::hypot(points[i].x - points[i - 1].x, points[i].y - points[i - 1].y);
		return sum;
	};
	/* Get what is square to the line at a point, one unit long. */
	auto across = [](const std::array<FacePosition, 12> &points, int first, int i) -> FacePosition {
		const FacePosition &a = points[first + std::max(i - 1, 0)];
		const FacePosition &b = points[first + std::min(i + 1, POINTS - 1)];
		double d = std::hypot(b.x - a.x, b.y - a.y);
		if (d == 0) d = 1;
		return {(a.y - b.y) / d, (b.x - a.x) / d};
	};

	std::vector<FacePosition> held;
	std::vector<FacePosition> what;
	for (int first : {0, POINTS}) {
		const double thickness = Clamp(length(to, first) / length(from, first), 0.8, 1.25);
		for (int i = 0; i < POINTS; i++) {
			const FacePosition from_side = across(from, first, i);
			const FacePosition to_side = across(to, first, i);
			for (double side : {0.0, HALF, -HALF}) {
				held.push_back({to[first + i].x + to_side.x * side * thickness, to[first + i].y + to_side.y * side * thickness});
				what.push_back({from[first + i].x + from_side.x * side, from[first + i].y + from_side.y * side});
			}
		}
	}

	/* Far away from them there is nothing to be bent. */
	static constexpr double REACH = 72;
	const auto [least_x, most_x] = std::ranges::minmax(held, {}, &FacePosition::x);
	const auto [least_y, most_y] = std::ranges::minmax(held, {}, &FacePosition::y);
	const Rect area{static_cast<int>(least_x.x - REACH), static_cast<int>(least_y.y - REACH), static_cast<int>(most_x.x + REACH), static_cast<int>(most_y.y + REACH)};
	const BentSheet sheet(held, what, 0.0005);
	return PartMap([&](FacePosition p) -> FacePosition {
		if (!IsInsideMM(p.x, area.left, area.right) || !IsInsideMM(p.y, area.top, area.bottom)) return {-1e5, -1e5};
		return sheet(p);
	});
}

/** A round place of the face that is drawn out or pushed. */
struct Bulge {
	FacePosition middle; ///< Its middle.
	double radius_x;     ///< How far it reaches to the sides.
	double radius_y;     ///< How far it reaches up and down.
	double grow_x;       ///< How much it becomes wider.
	double grow_y;       ///< How much it becomes higher.
	double push_x;       ///< How far it is pushed to the right.
	double push_y;       ///< How far it is pushed down.
};

/**
 * Get what the sizes of a face change.
 * @param face The face.
 * @param p Its points.
 * @return The places that are drawn out or pushed.
 */
static std::vector<Bulge> GetBulges(const PaintedFace &face, const FacePoints &p)
{
	std::vector<Bulge> result;
	auto add = [&](FaceSize size, const Bulge &b) {
		const double value = face[size] / static_cast<double>(PaintedFace::MAX_SIZE);
		if (value != 0) result.push_back({b.middle, b.radius_x, b.radius_y, b.grow_x * value, b.grow_y * value, b.push_x * value, b.push_y * value});
	};
	const FacePosition &nose = p[FacePoint::Nose];
	const FacePosition &mouth = p[FacePoint::Mouth];
	const FacePosition &chin = p[FacePoint::Chin];
	add(FaceSize::Eyes, {p[FacePoint::Eye1], 60, 44, 0.28, 0.34, 0, 0});
	add(FaceSize::Eyes, {p[FacePoint::Eye2], 40, 42, 0.20, 0.34, 0, 0});
	add(FaceSize::Nose, {{nose.x + 2, nose.y - 30}, 66, 74, 0.40, 0.34, 0, 0});
	add(FaceSize::NoseLength, {{nose.x + 6, nose.y - 8}, 60, 62, 0, 0, 4, 15});
	add(FaceSize::Mouth, {mouth, 84, 46, 0.30, 0.06, 0, 0});
	add(FaceSize::Lips, {mouth, 78, 38, 0.04, 0.46, 0, 0});
	add(FaceSize::Jaw, {{mouth.x - 128, mouth.y + 26}, 84, 104, 0, 0, -20, 4});
	add(FaceSize::Jaw, {{mouth.x + 62, mouth.y + 26}, 58, 96, 0, 0, 12, 2});
	add(FaceSize::Chin, {{chin.x, chin.y + 4}, 112, 92, 0, 0, 2, 26});
	add(FaceSize::Ears, {{p[FacePoint::EarBack].x + 36, (p[FacePoint::EarTop].y + p[FacePoint::EarLow].y) / 2}, 80, 104, 0.46, 0.40, 0, 0});
	return result;
}

/** Tells where the colour of a place comes from, when some places are drawn out or pushed. */
struct Bulging {
	std::vector<Bulge> bulges; ///< These places.

	/** Where the colour of a place comes from. */
	FacePosition operator()(FacePosition p) const
	{
		FacePosition result = p;
		for (const Bulge &b : this->bulges) {
			const double x = p.x - b.middle.x;
			const double y = p.y - b.middle.y;
			const double q = (x / b.radius_x) * (x / b.radius_x) + (y / b.radius_y) * (y / b.radius_y);
			if (q >= 1) continue;
			const double much = (1 - q) * (1 - q);
			result.x -= (x * b.grow_x + b.push_x) * much;
			result.y -= (y * b.grow_y + b.push_y) * much;
		}
		return result;
	}

	/** Where a point of the face comes to lie. */
	void Move(FacePosition &p) const
	{
		const FacePosition from = p;
		for (int i = 0; i < 6; i++) {
			const FacePosition there = (*this)(p);
			p.x += from.x - there.x;
			p.y += from.y - there.y;
		}
	}
};

/** The bare head with mouth, eyes, nose and eyebrows. */
struct BareFace {
	ColourLayer layer;  ///< What it looks like, on the whole canvas.
	FacePoints points;  ///< Its points. Those of eyes, nose and mouth lie where the parts have them.
	std::vector<FacePosition> nose_line; ///< The edge of the nose.
};

/**
 * Lay eyes, a nose or a mouth on the skin of a head. The part brings its light and shade, and the skin keeps its own colour.
 * @param[in,out] face The face.
 * @param skin The skin of the head, before anything was laid on it.
 * @param part The part.
 * @param map How it is bent.
 * @param iris The colour of the iris, or \c nullptr if it stays as it is painted.
 * @param scale 1 for a face in full size, 2 for one of half the size.
 */
static void LayOnSkin(ColourLayer &face, const ColourLayer &skin, const FacePartSpec &part, const PartMap &map, const Colour *iris, int scale)
{
	static constexpr float LIGHT[] = {0.3f, 0.55f, 0.15f};
	FacePictureFile &file = GetFacePictureFile();
	const ColourLayer layer = LayPart<4>(*file.Get(part.picture, scale), map, scale);
	Layer<2> keep;
	if (part.keep != NO_FACE_PICTURE) keep = LayPart<2>(*file.Get(part.keep, scale), map, scale);
	const std::shared_ptr<const PartPixels> around = file.Get(part.around, 1);
	const float around_x = static_cast<float>(around->width) / part.box.Width();
	const float around_y = static_cast<float>(around->height) / part.box.Height();
	const float iris_colour[] = {static_cast<float>(iris != nullptr ? iris->r : 0), static_cast<float>(iris != nullptr ? iris->g : 0), static_cast<float>(iris != nullptr ? iris->b : 0)};

	for (int y = layer.top; y < layer.top + layer.height; y++) {
		for (int x = layer.left; x < layer.left + layer.width; x++) {
			const ColourLayer::Pixel &own = layer.Row(y)[x - layer.left];
			if (own[3] == 0) continue;

			/* The skin that the part was painted on. */
			const PartMap::Place place = map.Get(x, y, scale);
			const float at_x = Clamp((place.x - part.box.left + 0.5f) * around_x - 0.5f, 0.0f, around->width - 1.0f);
			const float at_y = Clamp((place.y - part.box.top + 0.5f) * around_y - 0.5f, 0.0f, around->height - 1.0f);
			const int left = std::min(static_cast<int>(at_x), around->width - 2);
			const int top = std::min(static_cast<int>(at_y), around->height - 2);
			const float u = at_x - left;
			const float v = at_y - top;
			const uint8_t *cell = &around->data[(static_cast<size_t>(top) * around->width + left) * 3];
			const uint8_t *cell_below = cell + around->width * 3;

			const ColourLayer::Pixel &under = skin.Row(y)[x];
			const float covered = under[3] / 255.0f;
			const Layer<2>::Pixel kept = keep.Get(x, y);
			const float keeps = kept[1] / 255.0f;
			const float is_iris = iris != nullptr ? kept[0] / 255.0f : 0;
			const float covers = own[3] / 255.0f * std::max(covered, keeps);

			std::array<float, 3> painted;  // What the part shows here,
			std::array<float, 3> was;      // the skin that it was painted on,
			std::array<float, 3> is;       // and the skin that it lies on now.
			float light_painted = 0;
			float light_was = 0;
			float light_is = 0;
			for (int i = 0; i < 3; i++) {
				painted[i] = std::min(255.0f, own[i] * 255.0f / own[3]);
				was[i] = std::max(1.0f, (cell[i] * (1 - u) + cell[3 + i] * u) * (1 - v) + (cell_below[i] * (1 - u) + cell_below[3 + i] * u) * v);
				is[i] = covered > 0.02f ? under[i] / covered : was[i];
				light_painted += painted[i] * LIGHT[i];
				light_was += was[i] * LIGHT[i];
				light_is += is[i] * LIGHT[i];
			}

			/* The more both skins differ, the less count shine and colour, and the deep shades of a dark skin on a light one. */
			const float far_apart = std::min(1.0f, std::abs(std::log(std::max(light_is, 1.0f) / light_was)));
			const float ratio = std::max(light_painted, 1.0f) / light_was;
			const float shade = ratio > 1 ? 1 + (ratio - 1) * (1 - 0.5f * far_apart) : light_is > light_was ? std::pow(ratio, 1 - 0.4f * far_apart) : ratio;
			const float iris_light = is_iris > 0 ? light_painted / 128 : 0;

			ColourLayer::Pixel &to = face.Row(y)[x];
			for (int i = 0; i < 3; i++) {
				const float much = shade * std::pow(std::max(painted[i], 1.0f) / was[i] / ratio, 1 - 0.45f * far_apart);
				float value = much <= 1 ? is[i] * much : 255 - (255 - is[i]) * std::exp(-is[i] * (much - 1) / std::max(255 - is[i], 1.0f));
				value = painted[i] * keeps + value * (1 - keeps);
				if (is_iris > 0) {
					const float coloured = iris_light < 1 ? iris_colour[i] * iris_light : iris_colour[i] + (255 - iris_colour[i]) * std::min(1.0f, iris_light - 1);
					value = value * (1 - is_iris) + coloured * is_iris;
				}
				to[i] = static_cast<uint8_t>(Clamp(to[i] * (1 - covers) + value * covers + 0.5f, 0.0f, 255.0f));
			}
			to[3] = static_cast<uint8_t>(std::min(to[3] * (1 - covers) + 255 * covers + 0.5f, 255.0f));
		}
	}
}

/**
 * Put the bare head together with mouth, eyes, nose and eyebrows.
 * @param face The face.
 * @param scale 1 for full size, 2 for half the size.
 * @return The bare face.
 */
static BareFace MakeBareFace(const PaintedFace &face, int scale)
{
	FacePictureFile &file = GetFacePictureFile();
	const FaceHead &head = GetFaceHeads()[face[FacePart::Head]];

	BareFace result{ColourLayer{{0, 0, CANVAS_WIDTH / scale, CANVAS_HEIGHT / scale}}, head.points};
	const PartMap as_it_is{std::identity{}};
	LayOver(result.layer, LayPart<4>(*file.Get(head.skin, scale), as_it_is, scale));
	const ColourLayer skin = result.layer;

	/* Where a part puts the points of the face that belong to it. Glasses and beards go by them. */
	auto place = [&](const FacePartSpec &part, const Hanging &hanging, std::initializer_list<FacePoint> points) {
		const FacePoints &own = GetFaceHeads()[part.wearer].points;
		const Placing placing = GetPlacing(hanging, own, head.points);
		for (FacePoint point : points) result.points[point] = placing(own[point]);
		for (const FacePosition &p : part.line) result.nose_line.push_back(placing(p));
		return PartMap(placing.GetReverse());
	};

	const FacePartSpec &eyes = GetFacePart(face, FacePart::Eyes);
	const Colour *iris = face.eye_colour != 0 ? &GetFaceEyeColours()[face.eye_colour - 1].colour : nullptr;
	LayOnSkin(result.layer, skin, eyes, place(eyes, HANGING_EYES, {FacePoint::Eye1, FacePoint::Eye2}), iris, scale);
	const FacePartSpec &mouth = GetFacePart(face, FacePart::Mouth);
	LayOnSkin(result.layer, skin, mouth, place(mouth, HANGING_MOUTH, {FacePoint::Mouth, FacePoint::Mouth1, FacePoint::Mouth2, FacePoint::Lip}), nullptr, scale);
	const FacePartSpec &nose = GetFacePart(face, FacePart::Nose);
	LayOnSkin(result.layer, skin, nose, place(nose, HANGING_NOSE, {FacePoint::Nose}), nullptr, scale);

	if (const FacePartSpec &brows = GetFacePart(face, FacePart::Brows); brows.IsPainted()) {
		const double higher = face[FaceSize::BrowHeight] / static_cast<double>(PaintedFace::MAX_SIZE);
		const double frown = face[FaceSize::Frown] / static_cast<double>(PaintedFace::MAX_SIZE);
		std::array<FacePosition, 12> line = head.points.brows;
		for (int i = 0; i < 12; i++) line[i].y += -13 * higher + 14 * frown * ((i < 6 ? i : 11 - i) / 5.0 - 0.35);
		ColourLayer layer = LayPart<4>(*file.Get(brows.picture, scale), MakeBrowMap(GetFaceHeads()[brows.wearer].points.brows, line), scale);
		if (face.hair_colour != 0) DyeHair(layer, GetFaceHairColours()[face.hair_colour], brows.light);
		LayOver(result.layer, layer);
	}
	return result;
}

/**
 * Get the bare face. Those that were needed last are kept, because under another hat or in another coat they stay the same.
 * @param face The face.
 * @param scale 1 for full size, 2 for half the size.
 * @param forget Whether to let go of all that are kept, in place of getting one.
 * @return The bare face.
 */
static std::shared_ptr<const BareFace> GetBareFace(const PaintedFace &face, int scale, bool forget = false)
{
	struct Kept {
		PaintedFace face;
		int scale;
		std::shared_ptr<const BareFace> bare;
	};
	static std::list<Kept> kept; // The one that was needed last comes first.
	if (forget) {
		kept.clear();
		return nullptr;
	}

	/* Only what is seen of it counts. */
	PaintedFace same;
	for (FacePart part : {FacePart::Head, FacePart::Brows, FacePart::Eyes, FacePart::Nose, FacePart::Mouth}) same[part] = face[part];
	for (FaceSize size : {FaceSize::BrowHeight, FaceSize::Frown}) same[size] = face[size];
	same.eye_colour = face.eye_colour;
	same.hair_colour = face.hair_colour;

	auto it = std::ranges::find_if(kept, [&](const Kept &k) { return k.scale == scale && k.face == same; });
	if (it != std::end(kept)) {
		kept.splice(std::begin(kept), kept, it);
	} else {
		kept.push_front({same, scale, std::make_shared<BareFace>(MakeBareFace(same, scale))});
		/* A large one takes four times as much room as a small one. */
		int room = 32;
		std::erase_if(kept, [&room](const Kept &k) { return (room -= k.scale == 1 ? 4 : 1) < 0; });
	}
	return kept.front().bare;
}

/**
 * Darken what lies in a shadow.
 * @param[in,out] face What the shadow falls on, on the whole canvas.
 * @param shade The shadow, in a quarter of the size.
 * @param map How the part is bent that throws it.
 * @param scale 1 for a face in full size, 2 for one of half the size.
 */
static void LayShadow(ColourLayer &face, const PartPixels &shade, const PartMap &map, int scale)
{
	static constexpr int SCALE = 4; // Shadows are soft.
	for (int y = 0; y < face.height; y++) {
		ColourLayer::Pixel *to = face.Row(y);
		for (int x = 0; x < face.width; x++, to++) {
			if ((*to)[3] == 0) continue;
			const PartMap::Place place = map.Get(x, y, scale);
			const float at_x = (place.x - shade.left) / SCALE - 0.4f;
			const float at_y = (place.y - shade.top) / SCALE - 0.4f;
			if (at_x < 0 || at_y < 0 || at_x >= shade.width - 1 || at_y >= shade.height - 1) continue;

			const int left = static_cast<int>(at_x);
			const int top = static_cast<int>(at_y);
			const float u = at_x - left;
			const float v = at_y - top;
			const uint8_t *from = &shade.data[static_cast<size_t>(top) * shade.width + left];
			const float dark = ((from[0] * (1 - u) + from[1] * u) * (1 - v) + (from[shade.width] * (1 - u) + from[shade.width + 1] * u) * v) / 255;
			if (dark <= 0) continue;
			(*to)[0] = static_cast<uint8_t>((*to)[0] * (1 - 0.76f * dark) + 0.5f);
			(*to)[1] = static_cast<uint8_t>((*to)[1] * (1 - dark) + 0.5f);
			(*to)[2] = static_cast<uint8_t>(std::max((*to)[2] * (1 - 1.03f * dark) + 0.5f, 0.0f));
		}
	}
}

/**
 * Draw out or push some places of a face.
 * @param face The face, on the whole canvas.
 * @param map Where the colours come from.
 * @param scale 1 for a face in full size, 2 for one of half the size.
 * @return The changed face.
 */
static ColourLayer GetBulgedFace(const ColourLayer &face, const PartMap &map, int scale)
{
	ColourLayer result{face};
	const int cell = MAP_STEP / scale;
	for (int row = 0; row < CANVAS_HEIGHT / MAP_STEP; row++) {
		for (int column = 0; column < CANVAS_WIDTH / MAP_STEP; column++) {
			/* Most of it stays as it is. */
			bool changes = false;
			for (int i = 0; i < 4; i++) {
				const PartMap::Place &p = map.places[(row + (i >> 1)) * PartMap::COLUMNS + column + (i & 1)];
				changes |= p.x != (column + (i & 1)) * MAP_STEP || p.y != (row + (i >> 1)) * MAP_STEP;
			}
			if (!changes) continue;

			for (int y = row * cell; y < (row + 1) * cell; y++) {
				for (int x = column * cell; x < (column + 1) * cell; x++) {
					const PartMap::Place place = map.Get(x, y, scale);
					const float at_x = Clamp(place.x / scale, 0.0f, face.width - 1.001f);
					const float at_y = Clamp(place.y / scale, 0.0f, face.height - 1.001f);
					const int left = static_cast<int>(at_x);
					const int top = static_cast<int>(at_y);
					const float u = at_x - left;
					const float v = at_y - top;
					const ColourLayer::Pixel *from = &face.Row(top)[left];
					const ColourLayer::Pixel *from_below = from + face.width;
					for (int i = 0; i < 4; i++) {
						result.Row(y)[x][i] = static_cast<uint8_t>((from[0][i] * (1 - u) + from[1][i] * u) * (1 - v) + (from_below[0][i] * (1 - u) + from_below[1][i] * u) * v + 0.5f);
					}
				}
			}
		}
	}
	return result;
}

/** Puts a whole face together. */
class FaceMaker {
	/** A part that hangs on the head, and how it is bent. */
	struct Worn {
		const FacePartSpec &part;     ///< The part.
		const Hanging &hanging;       ///< What it hangs on.
		std::optional<PartMap> map{}; ///< How it is bent. It is found out when it is needed.
	};

	FacePictureFile &file;  ///< Where the parts come from.
	const PaintedFace &face; ///< The face.
	const FaceHead &head;   ///< Its bare head.
	const int scale;        ///< 1 for full size, 2 for half the size.
	FacePoints points;      ///< The points of the face as it is.

	/** Get how a part is bent. */
	const PartMap &GetMap(Worn &worn)
	{
		if (!worn.map.has_value()) {
			const bool own = worn.part.wearer == this->face[FacePart::Head];
			worn.map.emplace(MakePartMap(worn.hanging, GetFaceHeads()[worn.part.wearer].points, this->points, own ? std::span<const FaceHold>{} : worn.part.hold));
		}
		return *worn.map;
	}

	/** Lay one of the pictures of a part on the canvas. */
	template <int N = 4>
	Layer<N> Lay(Worn &worn, uint16_t picture)
	{
		return LayPart<N>(*this->file.Get(picture, this->scale), this->GetMap(worn), this->scale);
	}

	/** Lay hair or a beard on the canvas, in the colour of this face. */
	ColourLayer LayHair(Worn &worn, uint16_t picture)
	{
		ColourLayer result = this->Lay(worn, picture);
		if (this->face.hair_colour != 0) DyeHair(result, GetFaceHairColours()[this->face.hair_colour], worn.part.light);
		return result;
	}

	void LayChest(ColourLayer &result, const ColourLayer &body, Worn &clothes);

public:
	FaceMaker(const PaintedFace &face, int scale) : file(GetFacePictureFile()), face(face), head(GetFaceHeads()[face[FacePart::Head]]), scale(scale), points(head.points) {}

	ColourLayer Make();
};

/**
 * Lay the skin in an open collar on the canvas. It gets the colour of the wearer, measured where it meets the neck.
 * @param[in,out] result What has been put together until now.
 * @param body The head and the neck.
 * @param clothes The clothes.
 */
void FaceMaker::LayChest(ColourLayer &result, const ColourLayer &body, Worn &clothes)
{
	auto brightness = [](const std::array<float, 3> &c) { return 0.3f * c[0] + 0.59f * c[1] + 0.11f * c[2]; };

	ColourLayer chest = this->Lay(clothes, clothes.part.chest);
	std::array<float, 3> neck{};
	std::array<float, 3> skin{};
	int count = 0;
	for (int y = chest.top; y < chest.top + chest.height; y++) {
		const int at_y = y * this->scale;
		for (int x = chest.left; x < chest.left + chest.width; x++) {
			ColourLayer::Pixel &pixel = chest.Row(y)[x - chest.left];
			if (pixel[3] == 0) continue;
			if (at_y < this->points[FacePoint::Chin].y - 6 || (at_y < this->points[FacePoint::NeckRight].y && x * this->scale > this->points[FacePoint::NeckRight].x + 3)) {
				pixel = {};
				continue;
			}
			const ColourLayer::Pixel &below = body.Row(y)[x];
			if (pixel[3] <= 40 || pixel[3] >= 235 || below[3] <= 250) continue;
			count++;
			for (int i = 0; i < 3; i++) {
				neck[i] += below[i] / 255.0f;
				skin[i] += static_cast<float>(pixel[i]) / pixel[3];
			}
		}
	}

	const bool measured = count * this->scale * this->scale > 60;
	std::array<float, 3> ratio;
	for (int i = 0; i < 3; i++) {
		skin[i] = measured ? skin[i] / count : clothes.part.neck[i];
		neck[i] = measured ? neck[i] / count : this->head.neck[i];
		ratio[i] = neck[i] / skin[i];
	}

	/* Near its own tone the ratio of the colours counts, far from it the brightness alone. Otherwise a light neck would shine like gold. */
	const float middle = brightness(skin);
	const float far_apart = std::min(1.0f, std::abs(std::log(brightness(neck) / middle)) / 0.5f);
	static constexpr float DEPTH[] = {0.9f, 1.05f, 1.1f};
	for (ColourLayer::Pixel &pixel : chest.pixels) {
		if (pixel[3] == 0) continue;
		const float light = (0.3f * pixel[0] + 0.59f * pixel[1] + 0.11f * pixel[2]) / pixel[3] / middle;
		const float shade = light < 1 ? std::pow(light, 0.8f) : 1 + (light - 1) * 0.3f;
		for (int i = 0; i < 3; i++) {
			const float near_value = pixel[i] * ratio[i];
			const float far_value = std::min(1.0f, neck[i] * (shade < 1 ? std::pow(shade, DEPTH[i]) : shade)) * pixel[3];
			pixel[i] = static_cast<uint8_t>(std::min(near_value * (1 - far_apart) + far_value * far_apart + 0.5f, 255.0f));
		}
	}
	LayOver(result, chest);
}

/**
 * Put the face together.
 * @return The face on the whole canvas, with nothing behind it.
 */
ColourLayer FaceMaker::Make()
{
	const std::shared_ptr<const BareFace> bare = GetBareFace(this->face, this->scale);
	ColourLayer body = bare->layer;
	this->points = bare->points;
	std::vector<FacePosition> nose_line = bare->nose_line;

	const Bulging bulging{GetBulges(this->face, this->points)};
	const PartMap as_it_is{std::identity{}};
	std::optional<PartMap> bulged;
	if (!bulging.bulges.empty()) {
		bulged.emplace(bulging);
		body = GetBulgedFace(body, *bulged, this->scale);
		for (FacePosition &p : this->points.points) bulging.Move(p);
		for (FacePosition &p : nose_line) bulging.Move(p);
	}
	const CoverLayer jaw = LayPart<1>(*this->file.Get(this->head.jaw, this->scale), bulged.has_value() ? *bulged : as_it_is, this->scale);

	Worn clothes{GetFacePart(this->face, FacePart::Clothes), HANGING_CLOTHES};
	Worn beard{GetFacePart(this->face, FacePart::Beard), GetFacePart(this->face, FacePart::Beard).moustache ? HANGING_MOUSTACHE : HANGING_BEARD};
	Worn hair{GetFacePart(this->face, FacePart::Hair), HANGING_HAIR};
	Worn jewel{GetFacePart(this->face, FacePart::Hair), HANGING_JEWEL};
	Worn glasses{GetFacePart(this->face, FacePart::Glasses), HANGING_GLASSES};
	Worn hat{GetFacePart(this->face, FacePart::Hat), HANGING_HAT};

	for (Worn *worn : {&hair, &beard, &glasses, &hat}) {
		if (worn->part.shade != NO_FACE_PICTURE) LayShadow(body, *this->file.Get(worn->part.shade, 1), this->GetMap(*worn), this->scale);
	}
	ColourLayer front = body;
	if (clothes.part.cut != NO_FACE_PICTURE) TakeAway(body, this->Lay<1>(clothes, clothes.part.cut));
	std::optional<CoverLayer> hidden;
	if (hat.part.hide != NO_FACE_PICTURE) {
		hidden = this->Lay<1>(hat, hat.part.hide);
		TakeAway(body, *hidden);
		TakeAway(front, *hidden);
	} else if (hair.part.trim != NO_FACE_PICTURE) {
		const CoverLayer trim = this->Lay<1>(hair, hair.part.trim);
		TakeAway(body, trim);
		TakeAway(front, trim);
	}

	/* What lies behind the head. */
	ColourLayer result{{0, 0, CANVAS_WIDTH / this->scale, CANVAS_HEIGHT / this->scale}};
	auto lay_hair = [&](uint16_t picture) {
		ColourLayer layer = this->LayHair(hair, picture);
		if (hidden.has_value()) TakeAway(layer, *hidden);
		LayOver(result, layer);
	};
	if (hair.part.behind != NO_FACE_PICTURE) lay_hair(hair.part.behind);
	if (hair.part.jewel_behind != NO_FACE_PICTURE) LayOver(result, this->Lay(jewel, hair.part.jewel_behind));
	if (glasses.part.behind != NO_FACE_PICTURE) LayOver(result, this->Lay(glasses, glasses.part.behind));
	if (clothes.part.inside != NO_FACE_PICTURE) LayOver(result, this->Lay(clothes, clothes.part.inside));
	if (hat.part.under != NO_FACE_PICTURE) LayOver(result, this->Lay(hat, hat.part.under));
	LayOver(result, body);

	if (clothes.part.IsPainted()) {
		if (clothes.part.chest != NO_FACE_PICTURE) this->LayChest(result, body, clothes);
		LayOver(result, this->Lay(clothes, clothes.part.picture));
	} else {
		LayOver(result, LayPart<4>(*this->file.Get(this->head.shirt, this->scale), as_it_is, this->scale));
	}
	LayOver(result, front, [&jaw](int x, int y) { return jaw.Get(x, y)[0] / 255.0f; }); // The chin lies in front of the collar.

	if (beard.part.IsPainted()) LayOver(result, this->LayHair(beard, beard.part.picture));
	if (hair.part.IsPainted()) {
		lay_hair(hair.part.picture);
		if (hair.part.jewel != NO_FACE_PICTURE) LayOver(result, this->Lay(jewel, hair.part.jewel));
	}
	if (glasses.part.far_lens != NO_FACE_PICTURE) {
		/* The far lens stands behind the nose, whoever's nose it is. */
		LayOver(result, this->Lay(glasses, glasses.part.far_lens), [&](int x, int y) {
			const double at_x = x * this->scale;
			const double at_y = y * this->scale;
			if (nose_line.empty() || at_y < nose_line.front().y || at_y > nose_line.back().y) return 1.0f;
			size_t i = 1;
			while (i + 1 < nose_line.size() && nose_line[i].y < at_y) i++;
			const FacePosition &a = nose_line[i - 1];
			const FacePosition &b = nose_line[i];
			return static_cast<float>(Clamp((at_x - a.x - (b.x - a.x) * (at_y - a.y) / std::max(b.y - a.y, 0.01)) / this->scale + 0.5, 0.0, 1.0));
		});
	}
	if (glasses.part.IsPainted()) LayOver(result, this->Lay(glasses, glasses.part.picture));
	if (hat.part.IsPainted()) LayOver(result, this->Lay(hat, hat.part.picture));
	return result;
}

/** A picture of a face that has been put together. */
struct FinishedPicture {
	std::vector<Colour> pixels{}; ///< Its pixels, row by row.
	bool quickly = false; ///< It was made out of parts at half their size, although it is large.
	uint32_t used = 0; ///< When it was drawn last.
};

static std::map<FacePicture, FinishedPicture> _face_pictures; ///< The pictures that have been put together.
static uint32_t _face_picture_time = 0; ///< Counts the pictures that are drawn.
static constexpr size_t MOST_FACE_PIXELS = 12 << 20; ///< So many pixels are kept, about ten times what a window shows at the largest interface size.

/**
 * Can the managers have painted faces? If not, they have those of the original game.
 * @return Whether the player wants them, and there is what they are drawn from.
 */
bool ArePaintedFacesUsed()
{
	return _settings_client.gui.painted_faces && BlitterFactory::GetCurrentBlitter()->GetScreenDepth() == 32 && GetFacePictureFile().IsUsable();
}

/**
 * Has a picture been put together already?
 * @param picture The picture.
 * @return Whether it can be drawn at once.
 */
bool IsFacePictureReady(const FacePicture &picture)
{
	auto it = _face_pictures.find(picture);
	return it != std::end(_face_pictures) && !it->second.quickly;
}

/** Get the three colours of the ground, from top to bottom. */
static std::array<Colour, 3> GetGroundColours(Colours colour)
{
	auto get = [colour](Shade shade) { return _cur_palette.palette[GetColourGradient(colour, shade).p]; };
	return {get(Shade::Lighter), get(Shade::Normal), get(Shade::Darker)};
}

/**
 * Get the colour of a row of the ground.
 * @param colours The three colours of the ground.
 * @param y The row.
 * @param height How many rows there are.
 * @return The colour.
 */
static Colour GetGroundColour(const std::array<Colour, 3> &colours, int y, int height)
{
	static constexpr float MIDDLE = 0.55f;
	const float place = (y + 0.5f) / height;
	const Colour &a = colours[place < MIDDLE ? 0 : 1];
	const Colour &b = colours[place < MIDDLE ? 1 : 2];
	const float share = place < MIDDLE ? place / MIDDLE : (place - MIDDLE) / (1 - MIDDLE);
	auto mix = [share](uint8_t from, uint8_t to) { return static_cast<uint8_t>(from + (to - from) * share + 0.5f); };
	return {mix(a.r, b.r), mix(a.g, b.g), mix(a.b, b.b)};
}

/**
 * Put a picture of a face together, unless that has been done.
 * @param picture The picture.
 * @param quickly A coarser picture will do, such as while the player moves something. It is four times as fast.
 */
void MakeFacePicture(const FacePicture &picture, bool quickly)
{
	if (picture.width <= 0 || picture.height <= 0) return;
	const bool small = picture.width <= picture.view.width / 2;
	FinishedPicture &result = _face_pictures[picture];
	if (!result.pixels.empty() && (!result.quickly || quickly)) return;

	const int scale = small || quickly ? 2 : 1;
	const ColourLayer face = FaceMaker(picture.face, scale).Make();

	LoadingPicture whole{face.width, face.height};
	whole.pixels.reserve(face.pixels.size());
	for (const ColourLayer::Pixel &p : face.pixels) {
		auto channel = [covers = p[3]](uint8_t value) { return static_cast<uint8_t>(std::min(255, (value * 255 + covers / 2) / std::max<int>(covers, 1))); };
		whole.pixels.push_back(p[3] == 0 ? Colour{0, 0, 0, 0} : Colour{channel(p[0]), channel(p[1]), channel(p[2]), p[3]});
	}
	const double size = static_cast<double>(picture.view.width) / scale;
	const LoadingPicture shown = ScalePicture(whole, picture.width, picture.height,
			{static_cast<double>(picture.view.left) / scale, static_cast<double>(picture.view.top) / scale, size, size * picture.height / picture.width});

	const std::array<Colour, 3> ground = GetGroundColours(picture.colour);
	result.pixels.resize(shown.pixels.size());
	for (int y = 0; y < picture.height; y++) {
		const Colour behind = GetGroundColour(ground, y, picture.height);
		for (int x = 0; x < picture.width; x++) {
			const size_t i = static_cast<size_t>(y) * picture.width + x;
			const Colour &c = shown.pixels[i];
			auto mix = [covers = c.a](uint8_t over, uint8_t under) { return static_cast<uint8_t>((over * covers + under * (255 - covers) + 127) / 255); };
			result.pixels[i] = {mix(c.r, behind.r), mix(c.g, behind.g), mix(c.b, behind.b)};
		}
	}
	result.quickly = quickly && !small;
	result.used = ++_face_picture_time;

	/* Let go of the pictures that have not been drawn for the longest time. */
	size_t pixels = 0;
	for (const auto &[_, finished] : _face_pictures) pixels += finished.pixels.size();
	while (pixels > MOST_FACE_PIXELS && _face_pictures.size() > 1) {
		auto oldest = std::ranges::min_element(_face_pictures, {}, [](const auto &p) { return p.second.used; });
		pixels -= oldest->second.pixels.size();
		_face_pictures.erase(oldest);
	}
}

/**
 * Draw a picture of a face. If it has not been put together yet, that is done now.
 * @param picture The picture.
 * @param x Its left edge.
 * @param y Its upper edge.
 */
void DrawFacePicture(const FacePicture &picture, int x, int y)
{
	if (picture.width <= 0 || picture.height <= 0) return;
	if (!_face_pictures.contains(picture)) MakeFacePicture(picture);
	FinishedPicture &finished = _face_pictures[picture];
	finished.used = ++_face_picture_time;
	DrawPixels(Rect{0, 0, picture.width - 1, picture.height - 1}.Translate(x, y), finished.pixels);
}

/**
 * Draw the ground of a face alone.
 * @param r Where.
 * @param colour The colour of the company.
 */
void DrawFaceGround(const Rect &r, Colours colour)
{
	const std::array<Colour, 3> ground = GetGroundColours(colour);
	for (int y = r.top; y <= r.bottom; y++) GfxBlendRect({r.left, y, r.right, y}, GetGroundColour(ground, y - r.top, r.Height()));
}

/**
 * Get the largest place for a picture of a face within a rectangle.
 * @param r The rectangle.
 * @return The place, in the middle of it.
 */
Rect GetFacePictureRect(const Rect &r)
{
	const int width = std::min(r.Width(), r.Height() * FACE_VIEW_WIDTH / FACE_VIEW_HEIGHT);
	const int height = std::min<int>(r.Height(), CeilDiv(width * FACE_VIEW_HEIGHT, FACE_VIEW_WIDTH));
	const int left = CentreBounds(r.left, r.right, width);
	const int top = CentreBounds(r.top, r.bottom, height);
	return {left, top, left + width - 1, top + height - 1};
}

/** Let go of everything that only the window for choosing a face needs. */
void ForgetFacePictures()
{
	GetFacePictureFile().Forget();
	GetBareFace({}, 1, true);
	/* The last pictures stay: those of the window of the company are among them. */
	while (_face_pictures.size() > 8) _face_pictures.erase(std::ranges::min_element(_face_pictures, {}, [](const auto &p) { return p.second.used; }));
}
