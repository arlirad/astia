"""Portable PNG inspection and decoding helpers using only the standard library."""

from __future__ import annotations

import hashlib
import struct
import zlib
from dataclasses import dataclass
from typing import Iterator

PNG_SIGNATURE = b"\x89PNG\r\n\x1a\n"

WIDTH = 3072
HEIGHT = 1024
DPI = 96
PIXELS_PER_METER = round(DPI / 0.0254)
BIT_DEPTH = 8
COLOR_TYPE_GREYSCALE = 0
COLOR_TYPE_TRUECOLOUR = 2
COLOR_TYPE_INDEXED = 3
COLOR_TYPE_GREYSCALE_ALPHA = 4
COLOR_TYPE_RGBA = 6
INTERLACE_NONE = 0
BYTES_PER_PIXEL = 4
MAX_DIMENSION = 1 << 14
MAX_PIXELS = 1 << 24
MAX_PALETTE_ENTRIES = 256
MAX_KEYWORD_LENGTH = 79
MAX_TEXT_LENGTH = 1 << 20
CRITICAL_CHUNK_TYPES = frozenset({b"IHDR", b"PLTE", b"IDAT", b"IEND"})
UPPERCASE_BYTES = frozenset(range(ord("A"), ord("Z") + 1))
LOWERCASE_BYTES = frozenset(range(ord("a"), ord("z") + 1))


@dataclass(frozen=True)
class PngInfo:
    width: int
    height: int
    bit_depth: int
    color_type: int
    interlace: int
    pixels_per_meter_x: int | None
    pixels_per_meter_y: int | None
    density_unit: int | None


def _validate_chunk_type(chunk_type: bytes) -> None:
    if len(chunk_type) != 4 or any(
        byte not in UPPERCASE_BYTES and byte not in LOWERCASE_BYTES
        for byte in chunk_type
    ):
        raise ValueError(f"invalid PNG chunk type {chunk_type!r}")


def _is_critical_chunk(chunk_type: bytes) -> bool:
    return chunk_type[0] in UPPERCASE_BYTES


def iter_chunks(data: bytes) -> Iterator[tuple[bytes, bytes]]:
    if not data.startswith(PNG_SIGNATURE):
        raise ValueError("not a PNG file")
    offset = len(PNG_SIGNATURE)
    while offset < len(data):
        if offset + 8 > len(data):
            raise ValueError("truncated PNG chunk header")
        length = struct.unpack(">I", data[offset : offset + 4])[0]
        chunk_type = data[offset + 4 : offset + 8]
        _validate_chunk_type(chunk_type)
        end = offset + 12 + length
        if end > len(data):
            raise ValueError("truncated PNG chunk")
        payload = data[offset + 8 : offset + 8 + length]
        expected_crc = struct.unpack(">I", data[offset + 8 + length : end])[0]
        if zlib.crc32(chunk_type + payload) & 0xFFFFFFFF != expected_crc:
            raise ValueError(f"bad CRC for PNG chunk {chunk_type!r}")
        yield chunk_type, payload
        offset = end
    if offset != len(data):
        raise ValueError("trailing bytes after PNG chunks")


def pack_chunk(chunk_type: bytes, payload: bytes) -> bytes:
    crc = zlib.crc32(chunk_type + payload) & 0xFFFFFFFF
    return (
        struct.pack(">I", len(payload)) + chunk_type + payload + struct.pack(">I", crc)
    )


def _validate_dimensions(width: int, height: int) -> None:
    if width == 0 or height == 0:
        raise ValueError("PNG dimensions must be nonzero")
    if width > MAX_DIMENSION or height > MAX_DIMENSION or width * height > MAX_PIXELS:
        raise ValueError(
            f"PNG dimensions {width}x{height} exceed the supported limit "
            f"({MAX_DIMENSION} per side, {MAX_PIXELS} pixels)"
        )


def _validate_plte_chunk(payload: bytes, color_type: int) -> int:
    if color_type in (COLOR_TYPE_GREYSCALE, COLOR_TYPE_GREYSCALE_ALPHA):
        raise ValueError(f"PNG PLTE chunk is forbidden for colour type {color_type}")
    if len(payload) % 3 or not 3 <= len(payload) <= 3 * MAX_PALETTE_ENTRIES:
        raise ValueError(f"invalid PNG PLTE chunk length {len(payload)}")
    return len(payload) // 3


def _validate_trns_chunk(
    payload: bytes, color_type: int, saw_plte: bool, palette_entries: int
) -> None:
    if color_type in (COLOR_TYPE_GREYSCALE_ALPHA, COLOR_TYPE_RGBA):
        raise ValueError(f"PNG tRNS chunk is forbidden for colour type {color_type}")
    if color_type == COLOR_TYPE_GREYSCALE:
        valid_length = len(payload) == 2
    elif color_type == COLOR_TYPE_TRUECOLOUR:
        valid_length = len(payload) == 6
    elif color_type == COLOR_TYPE_INDEXED:
        if not saw_plte:
            raise ValueError("PNG tRNS chunk must follow PLTE")
        valid_length = 1 <= len(payload) <= palette_entries
    else:
        valid_length = True
    if not valid_length:
        raise ValueError(f"invalid PNG tRNS chunk length {len(payload)}")


def _keyword_payload(payload: bytes, chunk_type: bytes) -> bytes:
    keyword_end = payload.find(b"\x00")
    if not 1 <= keyword_end <= MAX_KEYWORD_LENGTH:
        raise ValueError(f"invalid PNG {chunk_type!r} keyword")
    keyword = payload[:keyword_end]
    if (
        keyword.startswith(b" ")
        or keyword.endswith(b" ")
        or b"  " in keyword
        or any(byte < 32 or 127 <= byte <= 160 for byte in keyword)
    ):
        raise ValueError(f"invalid PNG {chunk_type!r} keyword")
    return payload[keyword_end + 1 :]


def _validate_zlib_stream(compressed: bytes, chunk_type: bytes) -> None:
    decompressor = zlib.decompressobj()
    try:
        raw = decompressor.decompress(compressed, MAX_TEXT_LENGTH + 1)
    except zlib.error as error:
        raise ValueError(
            f"invalid PNG {chunk_type!r} compression stream: {error}"
        ) from None
    if len(raw) > MAX_TEXT_LENGTH:
        raise ValueError(
            f"PNG {chunk_type!r} text exceeds the supported length {MAX_TEXT_LENGTH}"
        )
    if not decompressor.eof:
        raise ValueError(f"truncated PNG {chunk_type!r} compression stream")
    if decompressor.unused_data:
        raise ValueError(f"trailing bytes after PNG {chunk_type!r} compression stream")


def _validate_text_chunk(payload: bytes) -> None:
    _keyword_payload(payload, b"tEXt")


def _validate_compressed_text_chunk(payload: bytes) -> None:
    remainder = _keyword_payload(payload, b"zTXt")
    if not remainder or remainder[0] != 0:
        raise ValueError("invalid PNG zTXt chunk")
    _validate_zlib_stream(remainder[1:], b"zTXt")


def _validate_international_text_chunk(payload: bytes) -> None:
    remainder = _keyword_payload(payload, b"iTXt")
    if len(remainder) < 2 or remainder[0] not in (0, 1) or remainder[1] != 0:
        raise ValueError("invalid PNG iTXt chunk")
    body = remainder[2:]
    language_end = body.find(b"\x00")
    if language_end < 0:
        raise ValueError("invalid PNG iTXt chunk")
    text_start = body.find(b"\x00", language_end + 1)
    if text_start < 0:
        raise ValueError("invalid PNG iTXt chunk")
    if remainder[0] == 1:
        _validate_zlib_stream(body[text_start + 1 :], b"iTXt")


def _validate_icc_profile_chunk(payload: bytes) -> None:
    remainder = _keyword_payload(payload, b"iCCP")
    if len(remainder) < 2 or remainder[0] != 0:
        raise ValueError("invalid PNG iCCP chunk")
    _validate_zlib_stream(remainder[1:], b"iCCP")


AUXILIARY_CHUNK_VALIDATORS = {
    b"tEXt": _validate_text_chunk,
    b"zTXt": _validate_compressed_text_chunk,
    b"iTXt": _validate_international_text_chunk,
    b"iCCP": _validate_icc_profile_chunk,
}


def read_png_info(data: bytes) -> PngInfo:
    width = height = bit_depth = color_type = interlace = None
    density = None
    saw_plte = False
    saw_trns = False
    palette_entries = 0
    saw_iend = False
    idat_started = False
    idat_finished = False
    for index, (chunk_type, payload) in enumerate(iter_chunks(data)):
        if index == 0:
            if chunk_type != b"IHDR" or len(payload) != 13:
                raise ValueError("PNG must start with a valid IHDR chunk")
            (
                width,
                height,
                bit_depth,
                color_type,
                compression,
                filter_method,
                interlace,
            ) = struct.unpack(">IIBBBBB", payload)
            if compression != 0 or filter_method != 0:
                raise ValueError("unsupported PNG compression or filter method")
            continue
        if saw_iend:
            raise ValueError("PNG chunk after IEND")
        if chunk_type not in CRITICAL_CHUNK_TYPES and _is_critical_chunk(chunk_type):
            raise ValueError(
                "unsupported PNG critical chunk "
                f"{chunk_type.decode('ascii', 'replace')}"
            )
        if chunk_type == b"IDAT":
            if idat_finished:
                raise ValueError("nonconsecutive PNG IDAT chunk")
            idat_started = True
            continue
        if idat_started:
            idat_finished = True
        if chunk_type == b"IHDR":
            raise ValueError("duplicate PNG IHDR chunk")
        elif chunk_type == b"PLTE":
            if idat_started:
                raise ValueError("PNG PLTE chunk must precede IDAT")
            if saw_plte:
                raise ValueError("duplicate PNG PLTE chunk")
            if saw_trns:
                raise ValueError("PNG tRNS chunk must follow PLTE")
            palette_entries = _validate_plte_chunk(payload, color_type)
            saw_plte = True
        elif chunk_type == b"tRNS":
            if idat_started:
                raise ValueError("PNG tRNS chunk must precede IDAT")
            if saw_trns:
                raise ValueError("duplicate PNG tRNS chunk")
            _validate_trns_chunk(payload, color_type, saw_plte, palette_entries)
            saw_trns = True
        elif chunk_type == b"pHYs":
            if len(payload) != 9:
                raise ValueError("invalid PNG pHYs chunk")
            density = struct.unpack(">IIB", payload)
        elif chunk_type in AUXILIARY_CHUNK_VALIDATORS:
            AUXILIARY_CHUNK_VALIDATORS[chunk_type](payload)
        elif chunk_type == b"IEND":
            if payload:
                raise ValueError("invalid PNG IEND chunk")
            saw_iend = True
    if width is None or height is None:
        raise ValueError("PNG has no IHDR chunk")
    _validate_dimensions(width, height)
    if not saw_iend:
        raise ValueError("PNG has no IEND chunk")
    if color_type == COLOR_TYPE_INDEXED and not saw_plte:
        raise ValueError("PNG indexed image has no PLTE chunk")
    return PngInfo(
        width=width,
        height=height,
        bit_depth=bit_depth,
        color_type=color_type,
        interlace=interlace,
        pixels_per_meter_x=density[0] if density else None,
        pixels_per_meter_y=density[1] if density else None,
        density_unit=density[2] if density else None,
    )


def _unfilter_line(
    filter_type: int, line: bytearray, previous: bytearray, stride: int
) -> None:
    if filter_type == 0:
        return
    if filter_type == 1:
        for index in range(BYTES_PER_PIXEL, stride):
            line[index] = (line[index] + line[index - BYTES_PER_PIXEL]) & 0xFF
        return
    if filter_type == 2:
        for index in range(stride):
            line[index] = (line[index] + previous[index]) & 0xFF
        return
    if filter_type == 3:
        for index in range(stride):
            left = line[index - BYTES_PER_PIXEL] if index >= BYTES_PER_PIXEL else 0
            line[index] = (line[index] + ((left + previous[index]) >> 1)) & 0xFF
        return
    if filter_type == 4:
        for index in range(stride):
            left = line[index - BYTES_PER_PIXEL] if index >= BYTES_PER_PIXEL else 0
            above = previous[index]
            upper_left = (
                previous[index - BYTES_PER_PIXEL] if index >= BYTES_PER_PIXEL else 0
            )
            estimate = left + above - upper_left
            distance_left = abs(estimate - left)
            distance_above = abs(estimate - above)
            distance_upper_left = abs(estimate - upper_left)
            if distance_left <= distance_above and distance_left <= distance_upper_left:
                predictor = left
            elif distance_above <= distance_upper_left:
                predictor = above
            else:
                predictor = upper_left
            line[index] = (line[index] + predictor) & 0xFF
        return
    raise ValueError(f"unknown PNG filter type {filter_type}")


def _inflate_exact(compressed: bytes, expected: int) -> bytes:
    decompressor = zlib.decompressobj()
    limit = expected + 1
    raw = bytearray()
    pending = compressed
    while not decompressor.eof:
        try:
            chunk = decompressor.decompress(pending, limit - len(raw))
        except zlib.error as error:
            raise ValueError(f"invalid PNG image data: {error}") from None
        raw.extend(chunk)
        if len(raw) >= limit:
            raise ValueError(f"PNG image data exceeds the expected length {expected}")
        if decompressor.eof:
            break
        if not decompressor.unconsumed_tail and not chunk and not pending:
            raise ValueError("truncated PNG image data")
        pending = decompressor.unconsumed_tail
    if decompressor.unused_data:
        raise ValueError("trailing bytes after PNG image data")
    if len(raw) != expected:
        raise ValueError(f"unexpected PNG image data length {len(raw)} != {expected}")
    return bytes(raw)


def decode_rgba(data: bytes) -> bytes:
    info = read_png_info(data)
    if (
        info.bit_depth != BIT_DEPTH
        or info.color_type != COLOR_TYPE_RGBA
        or info.interlace != INTERLACE_NONE
    ):
        raise ValueError("PNG must be 8-bit, non-interlaced RGBA")
    compressed = b"".join(
        payload for chunk_type, payload in iter_chunks(data) if chunk_type == b"IDAT"
    )
    if not compressed:
        raise ValueError("PNG has no IDAT data")
    stride = info.width * BYTES_PER_PIXEL
    expected = info.height * (stride + 1)
    raw = _inflate_exact(compressed, expected)
    output = bytearray(info.height * stride)
    previous = bytearray(stride)
    position = 0
    for row in range(info.height):
        filter_type = raw[position]
        position += 1
        line = bytearray(raw[position : position + stride])
        position += stride
        _unfilter_line(filter_type, line, previous, stride)
        start = row * stride
        output[start : start + stride] = line
        previous = line
    return bytes(output)


def pixel_sha256(data: bytes) -> str:
    return hashlib.sha256(decode_rgba(data)).hexdigest()
