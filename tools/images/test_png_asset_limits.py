import struct
import unittest
import zlib

try:
    from .png_asset import (
        MAX_DIMENSION,
        MAX_TEXT_LENGTH,
        PNG_SIGNATURE,
        decode_rgba,
        iter_chunks,
        pack_chunk,
        pixel_sha256,
        read_png_info,
    )
except ImportError:
    from png_asset import (
        MAX_DIMENSION,
        MAX_TEXT_LENGTH,
        PNG_SIGNATURE,
        decode_rgba,
        iter_chunks,
        pack_chunk,
        pixel_sha256,
        read_png_info,
    )


def png_bytes(width, height, idat=b"", extra_chunks=(), interlace=0):
    ihdr = struct.pack(">IIBBBBB", width, height, 8, 6, 0, 0, interlace)
    chunks = [pack_chunk(b"IHDR", ihdr)]
    for chunk_type, payload in extra_chunks:
        chunks.append(pack_chunk(chunk_type, payload))
    chunks.append(pack_chunk(b"IDAT", idat))
    chunks.append(pack_chunk(b"IEND", b""))
    return PNG_SIGNATURE + b"".join(chunks)


def ihdr_payload(width=1, height=1, color_type=6, interlace=0):
    return struct.pack(">IIBBBBB", width, height, 8, color_type, 0, 0, interlace)


def assemble_png(chunks):
    return PNG_SIGNATURE + b"".join(
        pack_chunk(chunk_type, payload) for chunk_type, payload in chunks
    )


class PngDecodeLimitTest(unittest.TestCase):
    def test_small_valid_png_decodes(self):
        rows = (bytes(range(12)), bytes(range(12, 24)))
        raw = b"".join(b"\x00" + row for row in rows)

        pixels = decode_rgba(png_bytes(3, 2, zlib.compress(raw)))

        self.assertEqual(pixels, b"".join(rows))

    def test_zip_bomb_idat_is_rejected_before_expansion(self):
        data = png_bytes(1, 1, zlib.compress(b"\x00" * (4 << 20)))

        self.assertLess(len(data), 16 << 10)
        with self.assertRaisesRegex(ValueError, "exceeds the expected length"):
            decode_rgba(data)
        with self.assertRaisesRegex(ValueError, "exceeds the expected length"):
            pixel_sha256(data)

    def test_absurd_ihdr_dimensions_are_rejected(self):
        for width, height in (
            (0, 1),
            (1, 0),
            (MAX_DIMENSION + 1, 1),
            (1, MAX_DIMENSION + 1),
            (MAX_DIMENSION, MAX_DIMENSION),
        ):
            with self.subTest(width=width, height=height):
                data = png_bytes(width, height, zlib.compress(b""))

                with self.assertRaisesRegex(ValueError, "dimensions"):
                    read_png_info(data)
                with self.assertRaisesRegex(ValueError, "dimensions"):
                    decode_rgba(data)

    def test_malformed_icc_profile_chunk_is_rejected(self):
        for payload in (
            b"no-terminator",
            b"\x00profile",
            b"profile\x00\x01data",
            b"profile\x00\x00",
        ):
            with self.subTest(payload=payload):
                data = png_bytes(1, 1, zlib.compress(b"\x00" * 5), [(b"iCCP", payload)])

                with self.assertRaisesRegex(ValueError, "iCCP"):
                    read_png_info(data)

    def test_malformed_text_chunks_are_rejected(self):
        cases = (
            (b"tEXt", b"\x00text"),
            (b"tEXt", b"k" * 80 + b"\x00text"),
            (b"zTXt", b"key\x00\x01" + zlib.compress(b"text")),
            (b"iTXt", b"key\x00\x02\x00\x00\x00text"),
            (b"iTXt", b"key\x00\x00\x00en\x00translated"),
        )
        for chunk_type, payload in cases:
            with self.subTest(chunk_type=chunk_type, payload=payload):
                data = png_bytes(
                    1, 1, zlib.compress(b"\x00" * 5), [(chunk_type, payload)]
                )

                with self.assertRaises(ValueError):
                    read_png_info(data)

    def test_compressed_text_chunks_require_a_zlib_stream(self):
        cases = (
            (b"zTXt", b"Comment\x00\x00not-zlib"),
            (b"zTXt", b"Comment\x00\x00"),
            (b"zTXt", b"Comment\x00\x00" + zlib.compress(b"hello")[:-4]),
            (b"zTXt", b"Comment\x00\x00" + zlib.compress(b"hello") + b"junk"),
            (b"iTXt", b"Comment\x00\x01\x00en\x00translated\x00not-zlib"),
            (
                b"iTXt",
                b"Comment\x00\x01\x00en\x00translated\x00"
                + zlib.compress(b"hello")[:-4],
            ),
            (
                b"iTXt",
                b"Comment\x00\x01\x00en\x00translated\x00"
                + zlib.compress(b"hello")
                + b"junk",
            ),
            (b"iCCP", b"profile\x00\x00not-zlib"),
        )
        for chunk_type, payload in cases:
            with self.subTest(chunk_type=chunk_type, payload=payload):
                data = png_bytes(
                    1, 1, zlib.compress(b"\x00" * 5), [(chunk_type, payload)]
                )

                with self.assertRaises(ValueError):
                    read_png_info(data)

    def test_compressed_text_chunk_errors_name_the_chunk(self):
        for chunk_type, keyword, text in (
            (b"zTXt", b"\x00\x00", b"not-zlib"),
            (b"iTXt", b"\x00\x01\x00en\x00translated\x00", b"not-zlib"),
            (b"iCCP", b"\x00\x00", b"not-zlib"),
        ):
            with self.subTest(chunk_type=chunk_type):
                payload = b"Comment" + keyword + text
                data = png_bytes(
                    1, 1, zlib.compress(b"\x00" * 5), [(chunk_type, payload)]
                )

                with self.assertRaisesRegex(ValueError, chunk_type.decode()):
                    read_png_info(data)

    def test_oversized_compressed_text_is_rejected(self):
        payload = b"Comment\x00\x00" + zlib.compress(b"a" * (MAX_TEXT_LENGTH + 1))
        data = png_bytes(1, 1, zlib.compress(b"\x00" * 5), [(b"zTXt", payload)])

        with self.assertRaisesRegex(ValueError, "exceeds the supported length"):
            read_png_info(data)

    def test_compressed_international_text_and_plain_text_are_accepted(self):
        data = png_bytes(
            1,
            1,
            zlib.compress(b"\x00" * 5),
            [
                (b"zTXt", b"Comment\x00\x00" + zlib.compress(b"hello")),
                (
                    b"iTXt",
                    b"Comment\x00\x01\x00en\x00translated\x00"
                    + zlib.compress(b"hello"),
                ),
                (b"iTXt", b"Comment\x00\x00\x00en\x00translated\x00not-zlib"),
                (b"iCCP", b"profile\x00\x00" + zlib.compress(b"icc")),
            ],
        )

        self.assertEqual(decode_rgba(data), b"\x00\x00\x00\x00")

    def test_well_formed_auxiliary_chunks_are_accepted(self):
        idat = zlib.compress(b"\x00" * 5)
        data = png_bytes(
            1,
            1,
            idat,
            [
                (b"tEXt", b"Comment\x00hello"),
                (b"zTXt", b"Comment\x00\x00" + zlib.compress(b"hello")),
                (b"iTXt", b"Comment\x00\x00\x00en\x00hello\x00hello"),
                (b"iCCP", b"profile\x00\x00" + zlib.compress(b"icc")),
            ],
        )

        self.assertEqual(decode_rgba(data), b"\x00\x00\x00\x00")

    def test_trailing_bytes_after_zlib_stream_are_rejected(self):
        data = png_bytes(1, 1, zlib.compress(b"\x00" * 5) + b"junk")

        with self.assertRaisesRegex(ValueError, "trailing"):
            decode_rgba(data)

    def test_truncated_image_data_is_rejected(self):
        data = png_bytes(1, 1, zlib.compress(b"\x00" * 5)[:-4])

        with self.assertRaises(ValueError):
            decode_rgba(data)

    def test_interlaced_images_are_still_rejected(self):
        data = png_bytes(1, 1, zlib.compress(b"\x00" * 5), interlace=1)

        with self.assertRaisesRegex(ValueError, "non-interlaced"):
            decode_rgba(data)


class PngChunkOrderTest(unittest.TestCase):
    def test_nonconsecutive_idat_chunks_are_rejected(self):
        compressed = zlib.compress(b"\x00" * 5)
        data = assemble_png(
            [
                (b"IHDR", ihdr_payload()),
                (b"IDAT", compressed[:3]),
                (b"tEXt", b"Comment\x00hello"),
                (b"IDAT", compressed[3:]),
                (b"IEND", b""),
            ]
        )

        with self.assertRaisesRegex(ValueError, "nonconsecutive PNG IDAT"):
            read_png_info(data)
        with self.assertRaisesRegex(ValueError, "nonconsecutive PNG IDAT"):
            decode_rgba(data)

    def test_consecutive_idat_chunks_are_accepted(self):
        compressed = zlib.compress(b"\x00" * 5)
        data = assemble_png(
            [
                (b"IHDR", ihdr_payload()),
                (b"IDAT", compressed[:3]),
                (b"IDAT", compressed[3:]),
                (b"IEND", b""),
            ]
        )

        self.assertEqual(decode_rgba(data), b"\x00\x00\x00\x00")

    def test_ihdr_must_be_the_first_chunk(self):
        data = assemble_png(
            [
                (b"tEXt", b"Comment\x00hello"),
                (b"IHDR", ihdr_payload()),
                (b"IDAT", zlib.compress(b"\x00" * 5)),
                (b"IEND", b""),
            ]
        )

        with self.assertRaisesRegex(ValueError, "start with a valid IHDR"):
            read_png_info(data)

    def test_duplicate_ihdr_chunk_is_rejected(self):
        data = assemble_png(
            [
                (b"IHDR", ihdr_payload()),
                (b"IHDR", ihdr_payload()),
                (b"IDAT", zlib.compress(b"\x00" * 5)),
                (b"IEND", b""),
            ]
        )

        with self.assertRaisesRegex(ValueError, "duplicate PNG IHDR"):
            read_png_info(data)

    def test_missing_iend_chunk_is_rejected(self):
        data = assemble_png(
            [
                (b"IHDR", ihdr_payload()),
                (b"IDAT", zlib.compress(b"\x00" * 5)),
            ]
        )

        with self.assertRaisesRegex(ValueError, "no IEND"):
            read_png_info(data)
        with self.assertRaisesRegex(ValueError, "no IEND"):
            decode_rgba(data)

    def test_chunk_after_iend_is_rejected(self):
        compressed = zlib.compress(b"\x00" * 5)
        for trailing_chunk in (
            (b"IHDR", ihdr_payload()),
            (b"PLTE", b"\x00\x00\x00"),
            (b"IDAT", compressed),
            (b"tEXt", b"Comment\x00hello"),
            (b"prVt", b"proprietary"),
        ):
            with self.subTest(chunk_type=trailing_chunk[0]):
                data = assemble_png(
                    [
                        (b"IHDR", ihdr_payload()),
                        (b"IDAT", compressed),
                        (b"IEND", b""),
                        trailing_chunk,
                    ]
                )

                with self.assertRaisesRegex(ValueError, "after IEND"):
                    read_png_info(data)
                with self.assertRaisesRegex(ValueError, "after IEND"):
                    decode_rgba(data)

    def test_duplicate_iend_chunk_is_rejected(self):
        data = assemble_png(
            [
                (b"IHDR", ihdr_payload()),
                (b"IDAT", zlib.compress(b"\x00" * 5)),
                (b"IEND", b""),
                (b"IEND", b""),
            ]
        )

        with self.assertRaisesRegex(ValueError, "after IEND"):
            read_png_info(data)
        with self.assertRaisesRegex(ValueError, "after IEND"):
            decode_rgba(data)

    def test_iend_with_payload_is_rejected(self):
        data = assemble_png(
            [
                (b"IHDR", ihdr_payload()),
                (b"IDAT", zlib.compress(b"\x00" * 5)),
                (b"IEND", b"\x00"),
            ]
        )

        with self.assertRaisesRegex(ValueError, "invalid PNG IEND"):
            read_png_info(data)
        with self.assertRaisesRegex(ValueError, "invalid PNG IEND"):
            decode_rgba(data)

    def test_exactly_one_zero_length_iend_chunk_is_accepted(self):
        data = assemble_png(
            [
                (b"IHDR", ihdr_payload()),
                (b"IDAT", zlib.compress(b"\x00" * 5)),
                (b"IEND", b""),
            ]
        )

        chunks = list(iter_chunks(data))

        self.assertEqual([chunk_type for chunk_type, _ in chunks].count(b"IEND"), 1)
        self.assertEqual(chunks[-1], (b"IEND", b""))
        self.assertEqual(read_png_info(data).width, 1)
        self.assertEqual(decode_rgba(data), b"\x00\x00\x00\x00")

    def test_plte_after_idat_is_rejected(self):
        data = assemble_png(
            [
                (b"IHDR", ihdr_payload(color_type=2)),
                (b"IDAT", zlib.compress(b"\x00" * 5)),
                (b"PLTE", b"\x00\x00\x00"),
                (b"IEND", b""),
            ]
        )

        with self.assertRaisesRegex(ValueError, "PLTE chunk must precede IDAT"):
            read_png_info(data)

    def test_indexed_image_requires_plte(self):
        data = assemble_png(
            [
                (b"IHDR", ihdr_payload(color_type=3)),
                (b"IDAT", zlib.compress(b"\x00" * 2)),
                (b"IEND", b""),
            ]
        )

        with self.assertRaisesRegex(ValueError, "no PLTE"):
            read_png_info(data)

    def test_indexed_image_with_plte_is_accepted(self):
        data = assemble_png(
            [
                (b"IHDR", ihdr_payload(color_type=3)),
                (b"PLTE", b"\x00\x00\x00"),
                (b"IDAT", zlib.compress(b"\x00" * 2)),
                (b"IEND", b""),
            ]
        )

        self.assertEqual(read_png_info(data).color_type, 3)


class PngPaletteChunkTest(unittest.TestCase):
    def test_valid_rgba_png_without_plte_is_accepted(self):
        data = assemble_png(
            [
                (b"IHDR", ihdr_payload()),
                (b"IDAT", zlib.compress(b"\x00" * 5)),
                (b"IEND", b""),
            ]
        )

        self.assertEqual(decode_rgba(data), b"\x00\x00\x00\x00")

    def test_duplicate_plte_chunk_is_rejected(self):
        data = assemble_png(
            [
                (b"IHDR", ihdr_payload()),
                (b"PLTE", b"\x00\x00\x00"),
                (b"PLTE", b"\xff\xff\xff"),
                (b"IDAT", zlib.compress(b"\x00" * 5)),
                (b"IEND", b""),
            ]
        )

        with self.assertRaisesRegex(ValueError, "duplicate PNG PLTE"):
            read_png_info(data)
        with self.assertRaisesRegex(ValueError, "duplicate PNG PLTE"):
            decode_rgba(data)

    def test_plte_in_greyscale_image_is_rejected(self):
        for color_type in (0, 4):
            with self.subTest(color_type=color_type):
                data = assemble_png(
                    [
                        (b"IHDR", ihdr_payload(color_type=color_type)),
                        (b"PLTE", b"\x00\x00\x00"),
                        (b"IDAT", zlib.compress(b"\x00" * 5)),
                        (b"IEND", b""),
                    ]
                )

                with self.assertRaisesRegex(
                    ValueError,
                    f"PLTE chunk is forbidden for colour type {color_type}",
                ):
                    read_png_info(data)

    def test_trns_before_plte_is_rejected(self):
        for color_type, trns in ((2, b"\x00" * 6), (3, b"\x00")):
            with self.subTest(color_type=color_type):
                data = assemble_png(
                    [
                        (b"IHDR", ihdr_payload(color_type=color_type)),
                        (b"tRNS", trns),
                        (b"PLTE", b"\x00\x00\x00"),
                        (b"IDAT", zlib.compress(b"\x00" * 2)),
                        (b"IEND", b""),
                    ]
                )

                with self.assertRaisesRegex(ValueError, "tRNS chunk must follow PLTE"):
                    read_png_info(data)

    def test_valid_indexed_png_with_plte_and_trns_is_accepted(self):
        data = assemble_png(
            [
                (b"IHDR", ihdr_payload(color_type=3)),
                (b"PLTE", b"\x00\x00\x00\xff\xff\xff"),
                (b"tRNS", b"\x00\xff"),
                (b"IDAT", zlib.compress(b"\x00" * 2)),
                (b"IEND", b""),
            ]
        )

        self.assertEqual(read_png_info(data).color_type, 3)

    def test_plte_is_optional_for_truecolour_images(self):
        data = assemble_png(
            [
                (b"IHDR", ihdr_payload(color_type=2)),
                (b"PLTE", b"\x00\x00\x00"),
                (b"IDAT", zlib.compress(b"\x00" * 3)),
                (b"IEND", b""),
            ]
        )

        self.assertEqual(read_png_info(data).color_type, 2)

    def test_plte_with_implausible_length_is_rejected(self):
        for payload in (b"", b"\x00", b"\x00\x00", b"\x00" * 4, b"\x00" * 769):
            with self.subTest(length=len(payload)):
                data = assemble_png(
                    [
                        (b"IHDR", ihdr_payload()),
                        (b"PLTE", payload),
                        (b"IDAT", zlib.compress(b"\x00" * 5)),
                        (b"IEND", b""),
                    ]
                )

                with self.assertRaisesRegex(
                    ValueError, "invalid PNG PLTE chunk length"
                ):
                    read_png_info(data)

    def test_trns_with_implausible_length_is_rejected(self):
        cases = (
            (0, b"\x00", None),
            (0, b"\x00\x00\x00", None),
            (2, b"\x00" * 5, None),
            (3, b"\x00\x00", b"\x00\x00\x00"),
            (3, b"", b"\x00\x00\x00"),
        )
        for color_type, trns, plte in cases:
            with self.subTest(color_type=color_type, length=len(trns)):
                chunks = [(b"IHDR", ihdr_payload(color_type=color_type))]
                if plte is not None:
                    chunks.append((b"PLTE", plte))
                chunks.extend(
                    [
                        (b"tRNS", trns),
                        (b"IDAT", zlib.compress(b"\x00" * 2)),
                        (b"IEND", b""),
                    ]
                )

                with self.assertRaisesRegex(
                    ValueError, "invalid PNG tRNS chunk length"
                ):
                    read_png_info(assemble_png(chunks))

    def test_duplicate_trns_chunk_is_rejected(self):
        data = assemble_png(
            [
                (b"IHDR", ihdr_payload(color_type=3)),
                (b"PLTE", b"\x00\x00\x00"),
                (b"tRNS", b"\x00"),
                (b"tRNS", b"\x00"),
                (b"IDAT", zlib.compress(b"\x00" * 2)),
                (b"IEND", b""),
            ]
        )

        with self.assertRaisesRegex(ValueError, "duplicate PNG tRNS"):
            read_png_info(data)

    def test_trns_after_idat_is_rejected(self):
        data = assemble_png(
            [
                (b"IHDR", ihdr_payload(color_type=2)),
                (b"IDAT", zlib.compress(b"\x00" * 3)),
                (b"tRNS", b"\x00" * 6),
                (b"IEND", b""),
            ]
        )

        with self.assertRaisesRegex(ValueError, "tRNS chunk must precede IDAT"):
            read_png_info(data)

    def test_trns_in_alpha_image_is_rejected(self):
        for color_type in (4, 6):
            with self.subTest(color_type=color_type):
                data = assemble_png(
                    [
                        (b"IHDR", ihdr_payload(color_type=color_type)),
                        (b"tRNS", b"\x00" * 2),
                        (b"IDAT", zlib.compress(b"\x00" * 2)),
                        (b"IEND", b""),
                    ]
                )

                with self.assertRaisesRegex(
                    ValueError,
                    f"tRNS chunk is forbidden for colour type {color_type}",
                ):
                    read_png_info(data)

    def test_truncated_palette_chunk_is_rejected_cleanly(self):
        valid = assemble_png(
            [
                (b"IHDR", ihdr_payload(color_type=3)),
                (b"PLTE", b"\x00\x00\x00"),
                (b"tRNS", b"\x00"),
                (b"IDAT", zlib.compress(b"\x00" * 2)),
                (b"IEND", b""),
            ]
        )

        with self.assertRaisesRegex(ValueError, "truncated PNG chunk"):
            read_png_info(valid[:-2])


class PngChunkTypeTest(unittest.TestCase):
    def test_unknown_critical_chunk_is_rejected(self):
        compressed = zlib.compress(b"\x00" * 5)
        for critical_chunk in ((b"CgBI", b""), (b"ABCD", b"private")):
            for chunks in (
                [
                    (b"IHDR", ihdr_payload()),
                    critical_chunk,
                    (b"IDAT", compressed),
                    (b"IEND", b""),
                ],
                [
                    (b"IHDR", ihdr_payload()),
                    (b"IDAT", compressed),
                    critical_chunk,
                    (b"IEND", b""),
                ],
            ):
                with self.subTest(chunk_type=critical_chunk[0], chunks=chunks):
                    data = assemble_png(chunks)

                    with self.assertRaisesRegex(
                        ValueError, f"critical chunk {critical_chunk[0].decode()}"
                    ):
                        read_png_info(data)
                    with self.assertRaisesRegex(
                        ValueError, f"critical chunk {critical_chunk[0].decode()}"
                    ):
                        decode_rgba(data)

    def test_unknown_ancillary_chunk_is_ignored(self):
        data = png_bytes(
            1,
            1,
            zlib.compress(b"\x00" * 5),
            [(b"prVt", b"proprietary"), (b"unKn", b"")],
        )

        self.assertEqual(read_png_info(data).width, 1)
        self.assertEqual(decode_rgba(data), b"\x00\x00\x00\x00")

    def test_unknown_ancillary_chunk_after_idat_is_ignored(self):
        data = assemble_png(
            [
                (b"IHDR", ihdr_payload()),
                (b"IDAT", zlib.compress(b"\x00" * 5)),
                (b"prVt", b"proprietary"),
                (b"IEND", b""),
            ]
        )

        self.assertEqual(decode_rgba(data), b"\x00\x00\x00\x00")

    def test_non_alphabetic_chunk_type_is_rejected(self):
        for chunk_type in (b"AB1D", b"ab d", b"aBc\x00"):
            with self.subTest(chunk_type=chunk_type):
                data = png_bytes(1, 1, zlib.compress(b"\x00" * 5), [(chunk_type, b"")])

                with self.assertRaisesRegex(ValueError, "invalid PNG chunk type"):
                    read_png_info(data)
                with self.assertRaisesRegex(ValueError, "invalid PNG chunk type"):
                    decode_rgba(data)

    def test_known_chunks_are_accepted(self):
        data = assemble_png(
            [
                (b"IHDR", ihdr_payload(color_type=3)),
                (b"PLTE", b"\x00\x00\x00"),
                (b"tEXt", b"Comment\x00hello"),
                (b"IDAT", zlib.compress(b"\x00" * 2)),
                (b"IEND", b""),
            ]
        )

        info = read_png_info(data)

        self.assertEqual((info.width, info.height, info.color_type), (1, 1, 3))


if __name__ == "__main__":
    unittest.main()
