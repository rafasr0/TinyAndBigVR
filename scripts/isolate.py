"""Keep the game's own local save path in an isolated x64 test copy."""
from hashlib import sha256

STOCK_SHA = 'd226adfc844ffa26d6f3dbccd43403272db4a327f448e0678414f4da6b619079'

VR_SHA = '950f0d6b1fa27a3d1bc7349a5299b1240623cde26a9d1d38089bfc4c2ecf68b5'

# Only the profile writer and reader in Tiny & Big Steam build 514136.
# Select the existing local-file path, including when Steam Cloud is on.
# This changes neither Steam libraries nor the user's Steam preferences.
LOCAL_SAVES = ((0xB2AEBC - 0xC00, '0f8449020000'),
               (0xB2B55A - 0xC00, '0f8403030000'))


def isolated_executable(source: bytes) -> bytes:
    if sha256(source).hexdigest() != STOCK_SHA:
        raise ValueError("Versão desconhecida. A execução foi bloqueada para proteger o save.")
    result = bytearray(source)
    for offset, expected in LOCAL_SAVES:
        if result[offset:offset + 6] != bytes.fromhex(expected):
            raise ValueError("Rotina de save incompatível.")
        # Same destination and same instruction length.
        result[offset:offset + 2] = b'\x90\xe9'
    # The VR executable calls the project's own controller module, linked
    # explicitly. The original XInput DLL is neither replaced nor modified.
    old = b"XINPUT1_3.dll\0"
    new = b"TinyVRPad.dll\0"
    if result.count(old) != 1 or len(new) != len(old):
        raise ValueError("Interface de entrada incompatível.")
    image = bytes(result.replace(old, new))
    if sha256(image).hexdigest() != VR_SHA:
        raise ValueError("Falha ao preparar a cópia do mod.")
    return image
