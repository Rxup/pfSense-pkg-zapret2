"""AES-256-CTR compatible with tgcrypto.ctr256_encrypt.

The ZapretGUI proxy calls tgcrypto, which pfSense does not package.
This module uses libcrypto and the same counter rules as
tgcrypto/ctr256.c: encrypt the current IV, XOR from the state offset,
and when the offset wraps, increment the IV from the last byte.
"""

from __future__ import annotations

import ctypes
from ctypes import c_int, c_void_p, create_string_buffer

_lib = ctypes.CDLL("/usr/lib/libcrypto.so")

_lib.EVP_CIPHER_CTX_new.restype = c_void_p
_lib.EVP_CIPHER_CTX_free.argtypes = [c_void_p]
_lib.EVP_aes_256_ecb.restype = c_void_p
_lib.EVP_EncryptInit_ex.argtypes = [c_void_p, c_void_p, c_void_p, ctypes.c_char_p, ctypes.c_char_p]
_lib.EVP_EncryptInit_ex.restype = c_int
_lib.EVP_CIPHER_CTX_set_padding.argtypes = [c_void_p, c_int]
_lib.EVP_CIPHER_CTX_set_padding.restype = c_int
_lib.EVP_EncryptUpdate.argtypes = [c_void_p, ctypes.c_char_p, ctypes.POINTER(c_int), ctypes.c_char_p, c_int]
_lib.EVP_EncryptUpdate.restype = c_int
_lib.EVP_EncryptFinal_ex.argtypes = [c_void_p, ctypes.c_char_p, ctypes.POINTER(c_int)]
_lib.EVP_EncryptFinal_ex.restype = c_int

_CIPHER = _lib.EVP_aes_256_ecb()
_CTX: dict[bytes, c_void_p] = {}


def _context(key: bytes) -> c_void_p:
    ctx = _CTX.get(key)
    if ctx:
        return ctx
    ctx = _lib.EVP_CIPHER_CTX_new()
    if not ctx:
        raise RuntimeError("EVP_CIPHER_CTX_new failed")
    if _lib.EVP_EncryptInit_ex(ctx, _CIPHER, None, key, None) != 1:
        _lib.EVP_CIPHER_CTX_free(ctx)
        raise RuntimeError("EVP_EncryptInit_ex failed")
    _lib.EVP_CIPHER_CTX_set_padding(ctx, 0)
    _CTX[key] = ctx
    return ctx


def _encrypt_block(key: bytes, block: bytes) -> bytes:
    ctx = _context(key)
    out = create_string_buffer(16)
    out_len = c_int(0)
    ok = _lib.EVP_EncryptUpdate(ctx, out, ctypes.byref(out_len), block, 16)
    if ok != 1 or out_len.value != 16:
        if _lib.EVP_EncryptInit_ex(ctx, _CIPHER, None, key, None) != 1:
            raise RuntimeError("EVP_EncryptInit_ex failed")
        _lib.EVP_CIPHER_CTX_set_padding(ctx, 0)
        out_len = c_int(0)
        if _lib.EVP_EncryptUpdate(ctx, out, ctypes.byref(out_len), block, 16) != 1 or out_len.value != 16:
            raise RuntimeError("EVP_EncryptUpdate failed")
    return out.raw


def ctr256_encrypt(data: bytes, key: bytes, iv: bytearray, state: bytearray) -> bytes:
    """Encrypt or decrypt one chunk. Updates iv and state in place."""
    if len(key) != 32:
        raise ValueError("AES-256 key must be 32 bytes")
    if len(iv) != 16 or len(state) != 1:
        raise ValueError("IV must be 16 bytes and state must be 1 byte")

    out = bytearray(data)
    chunk = bytearray(_encrypt_block(key, bytes(iv)))
    length = len(out)
    offset = 0
    while offset < length:
        for index in range(min(length - offset, 16)):
            position = state[0]
            out[offset + index] ^= chunk[position]
            position += 1
            if position >= 16:
                position = 0
            state[0] = position
            if position == 0:
                cursor = 15
                while cursor >= 0:
                    iv[cursor] = (iv[cursor] + 1) & 0xFF
                    if iv[cursor] != 0:
                        break
                    cursor -= 1
                chunk[:] = _encrypt_block(key, bytes(iv))
        offset += 16
    return bytes(out)
