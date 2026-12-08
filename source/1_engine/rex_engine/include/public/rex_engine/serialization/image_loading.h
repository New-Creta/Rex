#pragma once

#include "rex_engine/memory/blob_view.h"

#include "rex_engine/engine/types.h"

namespace rex
{
	struct ImageLoadResult
	{
		s32 width;
		s32 height;
		s32 num_channels;
		rsl::unique_array<u8> data;
	};

	// Parse a blob of binary data into an image
	// reading the image's dimensions and decompressing it
	// If desiredChannels is not 0, the image is converted to that number of channels
	// eg. passing 1 results in a 8 bit grayscale image, regardless of the format on disk
	ImageLoadResult load_image(memory::BlobView content, s32 desiredChannels = 0);
}