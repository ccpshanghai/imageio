// Copyright © 2026 CCP ehf.

#include "StdAfx.h"
#include "TestHelpers.h"
#include "MemoryStream.h"
#include "Tr2KtxHandler.h"

using namespace ImageIO;

namespace
{

// The other handlers' tests load a compiled-in file. There is no KTX2 asset to load yet -- this
// handler is the thing that will produce them -- so the fixtures are synthesised, which also
// means the payload can be a pattern chosen to make a misplaced mip obvious.
HostBitmap MakeAstc( PixelFormat format, uint32_t width, uint32_t height, uint32_t mipCount, uint8_t seed )
{
	HostBitmap bitmap;
	EXPECT_TRUE( bitmap.Create( width, height, mipCount, format ) );

	// A different value per mip level, so a mip written to the wrong offset is visible as a whole
	// level of the wrong byte rather than as a subtle difference.
	for( uint32_t level = 0; level < bitmap.GetTrueMipCount(); ++level )
	{
		uint8_t* data = reinterpret_cast<uint8_t*>( bitmap.GetMipRawData( level ) );
		const size_t size = bitmap.GetMipSize( level );
		for( size_t i = 0; i < size; ++i )
		{
			data[i] = uint8_t( seed + level * 17 + ( i & 0x3F ) );
		}
	}
	return bitmap;
}

void AssertRoundTrips( PixelFormat format, uint32_t width, uint32_t height, uint32_t mipCount )
{
	const HostBitmap written = MakeAstc( format, width, height, mipCount, 0x40 );
	ASSERT_TRUE( written.IsValid() );

	WriteMemoryStream out;
	ASSERT_TRUE( SaveImage( L"synthetic.ktx2", written, out ) );

	HostBitmap read;
	ReadMemoryStream in( out.GetData(), out.GetDataSize() );
	ASSERT_TRUE( ReadImage( in, LoadParameters( L"synthetic.ktx2" ), read ) );

	EXPECT_EQ( written.GetFormat(), read.GetFormat() );
	EXPECT_EQ( written.GetWidth(), read.GetWidth() );
	EXPECT_EQ( written.GetHeight(), read.GetHeight() );
	EXPECT_EQ( written.GetTrueMipCount(), read.GetTrueMipCount() );
	ASSERT_EQ( written.GetRawDataSize(), read.GetRawDataSize() );

	// Per level, not one memcmp over the whole buffer: the failure this is guarding against is
	// mips landing in the wrong order, and a single comparison would say "differs" without
	// saying where.
	for( uint32_t level = 0; level < written.GetTrueMipCount(); ++level )
	{
		const size_t size = written.GetMipSize( level );
		EXPECT_EQ( 0, memcmp( written.GetMipRawData( level ), read.GetMipRawData( level ), size ) )
			<< "level " << level << " of " << written.GetTrueMipCount();
	}
}


// A volume, for the 3D half of the handler. The same per-level seed as MakeAstc, so a mip that
// lands in the wrong place shows up as a whole level of the wrong byte rather than as a subtle
// difference.
HostBitmap MakeVolume( PixelFormat format, uint32_t width, uint32_t height, uint32_t depth, uint32_t mipCount, uint8_t seed )
{
	HostBitmap bitmap;
	const BitmapDimensions dimensions( TEX_TYPE_3D, format, width, height, depth, mipCount );
	EXPECT_TRUE( bitmap.CreateFromBitmapDimensions( dimensions ) );

	for( uint32_t level = 0; level < bitmap.GetTrueMipCount(); ++level )
	{
		uint8_t* data = reinterpret_cast<uint8_t*>( bitmap.GetMipRawData( level ) );
		const size_t size = bitmap.GetMipSize( level );
		for( size_t i = 0; i < size; ++i )
		{
			data[i] = uint8_t( seed + level * 17 + ( i & 0x3F ) );
		}
	}
	return bitmap;
}

void AssertVolumeRoundTrips( PixelFormat format, uint32_t width, uint32_t height, uint32_t depth, uint32_t mipCount )
{
	const HostBitmap written = MakeVolume( format, width, height, depth, mipCount, 0x20 );
	ASSERT_TRUE( written.IsValid() );

	WriteMemoryStream out;
	ASSERT_TRUE( SaveImage( L"synthetic.ktx2", written, out ) );

	HostBitmap read;
	ReadMemoryStream in( out.GetData(), out.GetDataSize() );
	ASSERT_TRUE( ReadImage( in, LoadParameters( L"synthetic.ktx2" ), read ) );

	EXPECT_EQ( TEX_TYPE_3D, read.GetType() );
	EXPECT_EQ( written.GetFormat(), read.GetFormat() );
	EXPECT_EQ( written.GetWidth(), read.GetWidth() );
	EXPECT_EQ( written.GetHeight(), read.GetHeight() );
	EXPECT_EQ( written.GetDepth(), read.GetDepth() );
	EXPECT_EQ( written.GetTrueMipCount(), read.GetTrueMipCount() );

	ASSERT_EQ( written.GetRawDataSize(), read.GetRawDataSize() );
	for( uint32_t level = 0; level < written.GetTrueMipCount(); ++level )
	{
		const size_t size = written.GetMipSize( level );
		EXPECT_EQ( 0, memcmp( written.GetMipRawData( level ), read.GetMipRawData( level ), size ) )
			<< "level " << level << " of " << written.GetTrueMipCount();
	}
}

// A cube map: a different seed per face as well as per level, so a face read into the wrong
// place shows up as a whole face of the wrong bytes.
HostBitmap MakeCube( PixelFormat format, uint32_t size, uint32_t mipCount )
{
	HostBitmap bitmap;
	const BitmapDimensions dimensions( TEX_TYPE_CUBE, format, size, size, 1, mipCount );
	EXPECT_TRUE( bitmap.CreateFromBitmapDimensions( dimensions ) );
	for( uint32_t face = 0; face < bitmap.GetArraySize(); ++face )
	{
		for( uint32_t level = 0; level < bitmap.GetTrueMipCount(); ++level )
		{
			uint8_t* data = reinterpret_cast<uint8_t*>( bitmap.GetMipRawData( level, face ) );
			const size_t bytes = bitmap.GetMipSize( level );
			for( size_t i = 0; i < bytes; ++i )
			{
				data[i] = uint8_t( face * 41 + level * 17 + ( i & 0x3F ) );
			}
		}
	}
	return bitmap;
}

void AssertCubeRoundTrips( PixelFormat format, uint32_t size, uint32_t mipCount )
{
	const HostBitmap written = MakeCube( format, size, mipCount );
	ASSERT_TRUE( written.IsValid() );

	WriteMemoryStream out;
	ASSERT_TRUE( SaveImage( L"synthetic.ktx2", written, out ) );
	uint32_t faceCount = 0;
	memcpy( &faceCount, static_cast<const uint8_t*>( out.GetData() ) + 36, 4 );
	EXPECT_EQ( 6u, faceCount );

	HostBitmap read;
	ReadMemoryStream in( out.GetData(), out.GetDataSize() );
	ASSERT_TRUE( ReadImage( in, LoadParameters( L"synthetic.ktx2" ), read ) );

	EXPECT_EQ( TEX_TYPE_CUBE, read.GetType() );
	EXPECT_EQ( 6u, read.GetArraySize() );
	EXPECT_EQ( written.GetFormat(), read.GetFormat() );
	EXPECT_EQ( size, read.GetWidth() );
	EXPECT_EQ( size, read.GetHeight() );
	EXPECT_EQ( written.GetTrueMipCount(), read.GetTrueMipCount() );
	ASSERT_EQ( written.GetRawDataSize(), read.GetRawDataSize() );
	for( uint32_t face = 0; face < 6; ++face )
	{
		for( uint32_t level = 0; level < written.GetTrueMipCount(); ++level )
		{
			EXPECT_EQ( 0, memcmp( written.GetMipRawData( level, face ), read.GetMipRawData( level, face ),
							  written.GetMipSize( level ) ) )
				<< "face " << face << " level " << level;
		}
	}
}

// A header good enough to reach the check under test, so that each refusal test changes exactly
// one field and cannot accidentally be refused for the wrong reason.
std::vector<uint8_t> MinimalHeader( uint32_t vkFormat, uint32_t supercompression )
{
	std::vector<uint8_t> bytes( 80 + 24, 0 );
	const uint8_t identifier[12] = { 0xAB, 0x4B, 0x54, 0x58, 0x20, 0x32, 0x30, 0xBB, 0x0D, 0x0A, 0x1A, 0x0A };
	memcpy( bytes.data(), identifier, sizeof( identifier ) );
	auto word = [&]( size_t offset, uint32_t value ) { memcpy( bytes.data() + offset, &value, 4 ); };
	word( 12, vkFormat );       // vkFormat
	word( 16, 1 );              // typeSize
	word( 20, 4 );              // pixelWidth
	word( 24, 4 );              // pixelHeight
	word( 28, 0 );              // pixelDepth
	word( 32, 0 );              // layerCount
	word( 36, 1 );              // faceCount
	word( 40, 1 );              // levelCount
	word( 44, supercompression );
	uint64_t offset = 104, length = 16;
	memcpy( bytes.data() + 80, &offset, 8 );
	memcpy( bytes.data() + 88, &length, 8 );
	memcpy( bytes.data() + 96, &length, 8 );
	return bytes;
}

Result ReadHeaderOnly( const std::vector<uint8_t>& bytes )
{
	HostBitmap bitmap;
	ReadMemoryStream in( bytes.data(), bytes.size() );
	return Ktx::ReadImage( in, LoadParameters( L"synthetic.ktx2" ), bitmap, nullptr );
}

}  // namespace


TEST( KtxHandler, TheExtensionIsKtx2AndNotKtx )
{
	EXPECT_TRUE( Ktx::IsKtxExtension( L"ktx2" ) );
	EXPECT_TRUE( Ktx::IsKtxExtension( L"KTX2" ) );

	// Plain .ktx is KTX version 1 -- a different header with a GL format enum and an endianness
	// field. Claiming it would mean being handed files this parser cannot read, and the failure
	// would look like a corrupt texture instead of the wrong container.
	EXPECT_FALSE( Ktx::IsKtxExtension( L"ktx" ) );
	EXPECT_FALSE( Ktx::IsKtxExtension( L"ktx22" ) );
	EXPECT_FALSE( Ktx::IsKtxExtension( L"dds" ) );
}

TEST( KtxHandler, RoundTripsAFourByFourPayload )
{
	AssertRoundTrips( PIXEL_FORMAT_ASTC_4x4_UNORM, 16, 16, 1 );
	AssertRoundTrips( PIXEL_FORMAT_ASTC_4x4_UNORM_SRGB, 16, 16, 1 );
}

TEST( KtxHandler, RoundTripsTheFootprintsThatAreNotFour )
{
	// 6x6 is M3's default block size and the one every `/ 4` in the tree used to get wrong, so it
	// is here at a size that is NOT a whole number of blocks: 50 texels is 9 blocks, not 8.
	AssertRoundTrips( PIXEL_FORMAT_ASTC_6x6_UNORM, 48, 36, 1 );
	AssertRoundTrips( PIXEL_FORMAT_ASTC_6x6_UNORM, 50, 50, 1 );
	AssertRoundTrips( PIXEL_FORMAT_ASTC_8x8_UNORM, 64, 64, 1 );
	AssertRoundTrips( PIXEL_FORMAT_ASTC_8x8_UNORM_SRGB, 33, 17, 1 );
}

TEST( KtxHandler, AnAstcImageNeedNotBeAWholeNumberOfBlocks )
{
	// HostBitmap::Create used to refuse any compressed image whose size was not a multiple of 4,
	// which is a convention this library chose for BC rather than a rule of the formats. ASTC does
	// not inherit it: the last block may be partial and the encoder pads it. 30x18 of ASTC 4x4 is
	// the case that was refused outright, and 50x50 of 6x6 is the one no `% n` test can express --
	// 256, the size the pipeline's textures actually are, is not a multiple of 6 either.
	AssertRoundTrips( PIXEL_FORMAT_ASTC_4x4_UNORM, 30, 18, 1 );
	AssertRoundTrips( PIXEL_FORMAT_ASTC_6x6_UNORM, 50, 50, 1 );
}

TEST( KtxHandler, AMipChainSurvivesTheSmallestFirstOrdering )
{
	// The trap this is for: KTX2 stores level images smallest-first while the level INDEX is
	// ordered largest-first. Reading the file sequentially produces exactly the right number of
	// bytes with every mip in the wrong place, so a size assertion cannot catch it -- only
	// comparing each level's contents can. MakeAstc gives every level a different byte for that
	// reason.
	AssertRoundTrips( PIXEL_FORMAT_ASTC_4x4_UNORM, 32, 32, 6 );
	AssertRoundTrips( PIXEL_FORMAT_ASTC_6x6_UNORM, 64, 64, 4 );
	// An 8x8 6x6 chain of 4 levels: HostBitmap's level offsets counted 4-texel block rows, so
	// levels 2 and 3 were read past the end of the 112-byte bitmap (an ASan report, not a
	// mismatch here: the write and the read-back were wrong the same way).
	AssertRoundTrips( PIXEL_FORMAT_ASTC_6x6_UNORM_SRGB, 8, 8, 4 );
	AssertRoundTrips( PIXEL_FORMAT_ASTC_8x8_UNORM, 16, 16, 5 );
}

TEST( KtxHandler, RefusesSupercompressionByName )
{
	// Refused rather than half-read: a supercompressed level index describes compressed byte
	// ranges, so reading them as payload yields a bitmap of the right size full of wrong bytes.
	const Result result = ReadHeaderOnly( MinimalHeader( 157, 1 /* Basis LZ */ ) );
	EXPECT_EQ( Result::HEADER_NOT_SUPPORTED, result.code );
	EXPECT_NE( std::string::npos, result.GetErrorMessage().find( "supercompression" ) )
		<< result.GetErrorMessage();
}

TEST( KtxHandler, RefusesAFormatItHasNoPixelFormatFor )
{
	// 145 is VK_FORMAT_BC7_UNORM_BLOCK: a real format, legal in KTX2, and not one this handler
	// carries. The message names the number so "we do not read that yet" is distinguishable from
	// "that file is broken".
	const Result result = ReadHeaderOnly( MinimalHeader( 145, 0 ) );
	EXPECT_EQ( Result::HEADER_NOT_SUPPORTED, result.code );
	EXPECT_NE( std::string::npos, result.GetErrorMessage().find( "145" ) ) << result.GetErrorMessage();
}

TEST( KtxHandler, RefusesAFileThatIsNotKtx2 )
{
	std::vector<uint8_t> bytes = MinimalHeader( 157, 0 );
	bytes[1] = 'X';  // break the identifier
	EXPECT_EQ( Result::INVALID_HEADER, ReadHeaderOnly( bytes ).code );
}

TEST( KtxHandler, RefusesALevelWhoseByteLengthDisagreesWithTheFormat )
{
	// The check that would catch a transcode stage emitting 6x6 data under a 4x4 label: the byte
	// count is the only field in the file that disagrees when the footprint is mislabelled.
	std::vector<uint8_t> bytes = MinimalHeader( 157, 0 );
	const uint64_t wrong = 32;  // a 4x4 image of ASTC 4x4 is one 16-byte block, not two
	memcpy( bytes.data() + 88, &wrong, 8 );

	const Result result = ReadHeaderOnly( bytes );
	EXPECT_EQ( Result::INVALID_DATA, result.code );
	EXPECT_NE( std::string::npos, result.GetErrorMessage().find( "32" ) ) << result.GetErrorMessage();
}

TEST( KtxHandler, SavingRefusesWhatReadingWouldRefuse )
{
	// Symmetry on purpose: a container this library can write but not read back is a trap, and
	// the round-trip tests above are what that symmetry is for.
	HostBitmap bc;
	ASSERT_TRUE( bc.Create( 16, 16, 1, PIXEL_FORMAT_BC7_UNORM ) );
	EXPECT_EQ( Result::SAVE_NOT_SUPPORTED, Ktx::IsSaveSupported( bc ).code );

	HostBitmap rgba;
	ASSERT_TRUE( rgba.Create( 16, 16, 1, PIXEL_FORMAT_B8G8R8A8_UNORM ) );
	EXPECT_EQ( Result::SAVE_NOT_SUPPORTED, Ktx::IsSaveSupported( rgba ).code );

	HostBitmap astc;
	ASSERT_TRUE( astc.Create( 16, 16, 1, PIXEL_FORMAT_ASTC_6x6_UNORM ) );
	EXPECT_EQ( Result::OK, Ktx::IsSaveSupported( astc ).code );
}

TEST( KtxHandler, ReadsAChainWhoseLevelSizesAreStatedIndependently )
{
	// AssertRoundTrips above cannot catch a wrong block count, and this is the test that says so.
	// It writes through SaveImage and sizes every level with GetMipSize -- the same function the
	// reader validates against -- so a writer and a reader that are wrong in the same way agree
	// perfectly. The staging tool is the third party that disagreed: it counts blocks from the
	// footprint, wrote a 24x24 6x6 chain, and the handler rejected level 2 as 16 bytes where 64
	// were "needed" -- because GetMipWidth padded a 6-texel mip up to 8, four being the only
	// block width the expression knew.
	//
	// So the sizes here are literals, derived on paper: 24 texels is ceil(24/6) = 4 blocks, and
	// every ASTC block is 16 bytes regardless of footprint. 4x4, 2x2, then 1x1 three times over,
	// because a mip smaller than one block still occupies one.
	const uint32_t width = 24, height = 24, levelCount = 5;
	const uint32_t sizes[levelCount] = { 4 * 4 * 16, 2 * 2 * 16, 16, 16, 16 };

	std::vector<uint8_t> bytes( 80 + 24 * levelCount, 0 );
	const uint8_t identifier[12] = { 0xAB, 0x4B, 0x54, 0x58, 0x20, 0x32, 0x30, 0xBB, 0x0D, 0x0A, 0x1A, 0x0A };
	memcpy( bytes.data(), identifier, sizeof( identifier ) );
	auto word = [&]( size_t offset, uint32_t value ) { memcpy( bytes.data() + offset, &value, 4 ); };
	word( 12, 165 );  // VK_FORMAT_ASTC_6x6_UNORM_BLOCK
	word( 16, 1 );
	word( 20, width );
	word( 24, height );
	word( 36, 1 );  // faceCount
	word( 40, levelCount );

	// Smallest level first in the file, largest first in the index -- the container's own
	// ordering, spelled out here rather than borrowed from the writer.
	uint64_t offset = bytes.size();
	std::vector<uint64_t> offsets( levelCount );
	for( uint32_t level = levelCount; level-- > 0; )
	{
		offsets[level] = offset;
		offset += sizes[level];
	}
	for( uint32_t level = 0; level < levelCount; ++level )
	{
		const uint64_t length = sizes[level];
		memcpy( bytes.data() + 80 + 24 * level, &offsets[level], 8 );
		memcpy( bytes.data() + 80 + 24 * level + 8, &length, 8 );
		memcpy( bytes.data() + 80 + 24 * level + 16, &length, 8 );
	}
	// A distinct byte per level, so a level read from the wrong offset is visible.
	for( uint32_t level = levelCount; level-- > 0; )
	{
		bytes.insert( bytes.end(), sizes[level], uint8_t( 0x10 + level ) );
	}

	HostBitmap bitmap;
	ReadMemoryStream in( bytes.data(), bytes.size() );
	const Result result = Ktx::ReadImage( in, LoadParameters( L"independent.ktx2" ), bitmap, nullptr );
	ASSERT_EQ( Result::OK, result.code ) << result.GetErrorMessage();

	EXPECT_EQ( PIXEL_FORMAT_ASTC_6x6_UNORM, bitmap.GetFormat() );
	EXPECT_EQ( width, bitmap.GetWidth() );
	EXPECT_EQ( height, bitmap.GetHeight() );
	ASSERT_EQ( levelCount, bitmap.GetTrueMipCount() );
	for( uint32_t level = 0; level < levelCount; ++level )
	{
		EXPECT_EQ( sizes[level], bitmap.GetMipSize( level ) ) << "level " << level;
		EXPECT_EQ( uint8_t( 0x10 + level ),
			*reinterpret_cast<const uint8_t*>( bitmap.GetMipRawData( level ) ) ) << "level " << level;
	}
}


TEST( KtxHandler, RoundTripsTheUncompressedFormatsTheCacheShips )
{
	// What the mobile cache actually ships after requirement 9 and 13: 8-bit RGBA for colour and
	// widened 24-bit sources, single channel masks, 16-bit UNORM, and half float for the lookup
	// tables that used to be 32-bit float.
	AssertRoundTrips( PIXEL_FORMAT_R8G8B8A8_UNORM, 16, 8, 1 );
	AssertRoundTrips( PIXEL_FORMAT_R8G8B8A8_UNORM_SRGB, 16, 8, 3 );
	AssertRoundTrips( PIXEL_FORMAT_R8_UNORM, 16, 8, 1 );
	AssertRoundTrips( PIXEL_FORMAT_R16G16B16A16_UNORM, 8, 8, 1 );
	AssertRoundTrips( PIXEL_FORMAT_R16_UNORM, 128, 128, 1 );
	AssertRoundTrips( PIXEL_FORMAT_R16_FLOAT, 1024, 1, 1 );
	AssertRoundTrips( PIXEL_FORMAT_R16G16B16A16_FLOAT, 512, 1, 1 );
	// 32-bit float world positions (the hangar traffic paths), which half float cannot hold.
	AssertRoundTrips( PIXEL_FORMAT_R32_FLOAT, 512, 4, 1 );
}

TEST( KtxHandler, WritesTheVulkanFormatNumbers )
{
	// The round trips above read through the same table they write through, so a wrong number
	// survives them. These are VkFormat values from vulkan_core.h; R16_SFLOAT is 76 (54 is the
	// DXGI number for R16_FLOAT, and as a VkFormat it means A8B8G8R8_SSCALED_PACK32).
	const std::pair<PixelFormat, uint32_t> expected[] = {
		{ PIXEL_FORMAT_R8_UNORM, 9 },
		{ PIXEL_FORMAT_R8G8B8A8_UNORM, 37 },
		{ PIXEL_FORMAT_R8G8B8A8_UNORM_SRGB, 43 },
		{ PIXEL_FORMAT_R16_UNORM, 70 },
		{ PIXEL_FORMAT_R16_FLOAT, 76 },
		{ PIXEL_FORMAT_R16G16B16A16_UNORM, 91 },
		{ PIXEL_FORMAT_R16G16B16A16_FLOAT, 97 },
		{ PIXEL_FORMAT_R32_FLOAT, 100 },
		{ PIXEL_FORMAT_ASTC_4x4_UNORM, 157 },
		{ PIXEL_FORMAT_ASTC_6x6_UNORM_SRGB, 166 },
		{ PIXEL_FORMAT_ASTC_8x8_UNORM, 171 },
		{ PIXEL_FORMAT_ASTC_4x4_SFLOAT, 1000066000u },
		{ PIXEL_FORMAT_ASTC_6x6_SFLOAT, 1000066004u },
		{ PIXEL_FORMAT_ASTC_8x8_SFLOAT, 1000066007u },
	};
	for( const auto& [format, vkFormat] : expected )
	{
		const HostBitmap written = MakeAstc( format, 16, 16, 1, 0x40 );
		ASSERT_TRUE( written.IsValid() );
		WriteMemoryStream out;
		ASSERT_TRUE( SaveImage( L"synthetic.ktx2", written, out ) );
		ASSERT_GE( out.GetDataSize(), 16u );
		uint32_t header = 0;
		memcpy( &header, static_cast<const uint8_t*>( out.GetData() ) + 12, 4 );
		EXPECT_EQ( vkFormat, header ) << "pixel format " << format;
	}
}

TEST( KtxHandler, RoundTripsAVolume )
{
	// pixelDepth is 0 in KTX2 for "not a volume", so a writer that forgets it produces a 2D file
	// whose level sizes are a quarter of what the index says -- caught by the reader's size check
	// rather than by this assertion, which wants the depth to survive as well.
	AssertVolumeRoundTrips( PIXEL_FORMAT_R8G8B8A8_UNORM, 8, 8, 4, 1 );
	AssertVolumeRoundTrips( PIXEL_FORMAT_R8G8B8A8_UNORM, 8, 8, 8, 3 );
	AssertVolumeRoundTrips( PIXEL_FORMAT_R16_FLOAT, 32, 32, 32, 2 );
}

TEST( KtxHandler, RoundTripsADepthSlicedAstcVolume )
{
	// Each slice is a 2D image of ASTC blocks (Vulkan's 3D image of a 2D ASTC format). The
	// sizes are the ones that go wrong first: 6x6 over 32 texels leaves a partial block, and the
	// smaller levels halve the depth as well as the width and height.
	AssertVolumeRoundTrips( PIXEL_FORMAT_ASTC_4x4_UNORM, 8, 8, 4, 1 );
	AssertVolumeRoundTrips( PIXEL_FORMAT_ASTC_6x6_UNORM, 32, 32, 32, 6 );
	AssertVolumeRoundTrips( PIXEL_FORMAT_ASTC_8x8_UNORM, 64, 64, 16, 7 );
}

TEST( KtxHandler, ReadsAnAstcVolumeLevelByItsSlicedSize )
{
	// A 4x4x4 volume of ASTC 4x4 holds one block per slice: 4 x 16 bytes. A reader that took the
	// level as one 2D image would want 16 and refuse the file; one that ignored the depth would
	// read a quarter of it.
	std::vector<uint8_t> bytes = MinimalHeader( 157, 0 );
	const uint32_t depth = 4;
	memcpy( bytes.data() + 28, &depth, 4 );
	const uint64_t offset = bytes.size(), length = 4 * 16;
	memcpy( bytes.data() + 80, &offset, 8 );
	memcpy( bytes.data() + 88, &length, 8 );
	memcpy( bytes.data() + 96, &length, 8 );
	bytes.resize( bytes.size() + length, 0x5a );

	HostBitmap read;
	ReadMemoryStream in( bytes.data(), bytes.size() );
	ASSERT_TRUE( ReadImage( in, LoadParameters( L"sliced.ktx2" ), read ) );
	EXPECT_EQ( TEX_TYPE_3D, read.GetType() );
	EXPECT_EQ( PIXEL_FORMAT_ASTC_4x4_UNORM, read.GetFormat() );
	EXPECT_EQ( 4u, read.GetDepth() );
	EXPECT_EQ( length, read.GetMipSize( 0 ) );
}

TEST( KtxHandler, SavesAVolumeOfABlockFormat )
{
	const BitmapDimensions volume( TEX_TYPE_3D, PIXEL_FORMAT_ASTC_4x4_UNORM, 8, 8, 4, 1 );
	EXPECT_EQ( Result::OK, Ktx::IsSaveSupported( volume ).code );

	const BitmapDimensions flat( TEX_TYPE_2D, PIXEL_FORMAT_R8G8B8A8_UNORM, 8, 8, 1, 1 );
	EXPECT_EQ( Result::OK, Ktx::IsSaveSupported( flat ).code );
}

TEST( KtxHandler, RoundTripsAnAstcHdrCubeMap )
{
	// Requirement 20: a cube map of ASTC HDR reads back with the right face count, size, format
	// and mip count. 6x6 at a size that is not a multiple of 6, so the last block per row is
	// partial, and a full chain down to 1x1.
	AssertCubeRoundTrips( PIXEL_FORMAT_ASTC_6x6_SFLOAT, 64, 7 );
	AssertCubeRoundTrips( PIXEL_FORMAT_ASTC_4x4_SFLOAT, 32, 1 );
	AssertCubeRoundTrips( PIXEL_FORMAT_ASTC_8x8_SFLOAT, 36, 6 );
}

TEST( KtxHandler, RoundTripsTwoDimensionalAstcHdr )
{
	AssertRoundTrips( PIXEL_FORMAT_ASTC_4x4_SFLOAT, 32, 32, 6 );
	AssertRoundTrips( PIXEL_FORMAT_ASTC_6x6_SFLOAT, 50, 50, 1 );
	AssertRoundTrips( PIXEL_FORMAT_ASTC_8x8_SFLOAT, 16, 16, 5 );
}

TEST( KtxHandler, RoundTripsLdrAndUncompressedCubeMaps )
{
	// The two other cube maps the mobile content has: reflection maps as ASTC LDR 4x4 and small
	// blurred ones left uncompressed (RGBA8).
	AssertCubeRoundTrips( PIXEL_FORMAT_ASTC_4x4_UNORM_SRGB, 128, 8 );
	AssertCubeRoundTrips( PIXEL_FORMAT_R8G8B8A8_UNORM, 32, 6 );
}

TEST( KtxHandler, ACubeMapLevelHoldsItsSixFacesInOrder )
{
	// Built by hand, not by the writer, so the reader's layout is checked against the
	// specification and not against itself: one level of six 4x4 ASTC faces, each face's block
	// filled with its own index.
	std::vector<uint8_t> bytes = MinimalHeader( 1000066000u, 0 );
	auto word = [&]( size_t offset, uint32_t value ) { memcpy( bytes.data() + offset, &value, 4 ); };
	word( 36, 6 );  // faceCount
	const uint64_t length = 6 * 16;
	memcpy( bytes.data() + 88, &length, 8 );
	memcpy( bytes.data() + 96, &length, 8 );
	for( uint8_t face = 0; face < 6; ++face )
	{
		bytes.insert( bytes.end(), 16, face );
	}

	HostBitmap read;
	ReadMemoryStream in( bytes.data(), bytes.size() );
	ASSERT_TRUE( ReadImage( in, LoadParameters( L"cube.ktx2" ), read ) );
	EXPECT_EQ( TEX_TYPE_CUBE, read.GetType() );
	EXPECT_EQ( PIXEL_FORMAT_ASTC_4x4_SFLOAT, read.GetFormat() );
	for( uint32_t face = 0; face < 6; ++face )
	{
		EXPECT_EQ( char( face ), read.GetMipRawData( 0, face )[0] ) << "face " << face;
		EXPECT_EQ( char( face ), read.GetMipRawData( 0, face )[15] ) << "face " << face;
	}
}

TEST( KtxHandler, ACubeMapChainStoresWholeLevelsSmallestFirst )
{
	// Built by hand like the test above. With more than one level the file groups the faces by
	// level, while HostBitmap groups the levels by face. 8x8 of ASTC 4x4 is four 16-byte blocks
	// a face, and its 4x4 level is one.
	const uint32_t levelCount = 2;
	const uint32_t faceSizes[levelCount] = { 4 * 16, 16 };

	std::vector<uint8_t> bytes = MinimalHeader( 1000066000u, 0 );
	bytes.resize( 80 + 24 * levelCount );
	auto word = [&]( size_t offset, uint32_t value ) { memcpy( bytes.data() + offset, &value, 4 ); };
	word( 20, 8 );  // pixelWidth
	word( 24, 8 );  // pixelHeight
	word( 36, 6 );  // faceCount
	word( 40, levelCount );

	uint64_t offset = bytes.size();
	for( uint32_t level = levelCount; level-- > 0; )
	{
		const uint64_t length = uint64_t( faceSizes[level] ) * 6;
		memcpy( bytes.data() + 80 + 24 * level, &offset, 8 );
		memcpy( bytes.data() + 80 + 24 * level + 8, &length, 8 );
		memcpy( bytes.data() + 80 + 24 * level + 16, &length, 8 );
		offset += length;
	}
	for( uint32_t level = levelCount; level-- > 0; )
	{
		for( uint32_t face = 0; face < 6; ++face )
		{
			bytes.insert( bytes.end(), faceSizes[level], uint8_t( 0x10 * ( level + 1 ) + face ) );
		}
	}

	HostBitmap read;
	ReadMemoryStream in( bytes.data(), bytes.size() );
	const Result result = Ktx::ReadImage( in, LoadParameters( L"cube.ktx2" ), read, nullptr );
	ASSERT_EQ( Result::OK, result.code ) << result.GetErrorMessage();
	ASSERT_EQ( TEX_TYPE_CUBE, read.GetType() );
	ASSERT_EQ( levelCount, read.GetTrueMipCount() );
	for( uint32_t level = 0; level < levelCount; ++level )
	{
		for( uint32_t face = 0; face < 6; ++face )
		{
			const char expected = char( 0x10 * ( level + 1 ) + face );
			const char* data = read.GetMipRawData( level, face );
			EXPECT_EQ( expected, data[0] ) << "face " << face << " level " << level;
			EXPECT_EQ( expected, data[faceSizes[level] - 1] ) << "face " << face << " level " << level;
		}
	}
}

TEST( KtxHandler, RefusesAnArray )
{
	std::vector<uint8_t> bytes = MinimalHeader( 157, 0 );
	const uint32_t two = 2;
	memcpy( bytes.data() + 32, &two, 4 );  // layerCount
	EXPECT_EQ( Result::HEADER_NOT_SUPPORTED, ReadHeaderOnly( bytes ).code );
}

TEST( KtxHandler, RefusesAFaceCountThatIsNeitherOneNorSix )
{
	std::vector<uint8_t> bytes = MinimalHeader( 157, 0 );
	const uint32_t three = 3;
	memcpy( bytes.data() + 36, &three, 4 );
	EXPECT_EQ( Result::HEADER_NOT_SUPPORTED, ReadHeaderOnly( bytes ).code );
}

TEST( KtxHandler, RefusesACubeMapWithFacesThatAreNotSquare )
{
	std::vector<uint8_t> bytes = MinimalHeader( 157, 0 );
	const uint32_t six = 6, eight = 8;
	memcpy( bytes.data() + 36, &six, 4 );
	memcpy( bytes.data() + 20, &eight, 4 );  // 8 wide, 4 high
	EXPECT_EQ( Result::INVALID_HEADER, ReadHeaderOnly( bytes ).code );
}

TEST( KtxHandler, SavesACubeMap )
{
	const BitmapDimensions cube( TEX_TYPE_CUBE, PIXEL_FORMAT_ASTC_6x6_SFLOAT, 64, 64, 1, 1 );
	EXPECT_EQ( Result::OK, Ktx::IsSaveSupported( cube ).code );
}
