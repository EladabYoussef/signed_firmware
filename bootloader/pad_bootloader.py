with open("build/Debug/bootloader.bin", "rb") as f:
    bootloader_contents = bytearray(f.read())

pad_length = 0x8000 - len(bootloader_contents)
bytes_to_pad = bytearray([0xff] * pad_length)

with open("build/Debug/bootloader.bin", "ba") as f:
    f.write(bytes_to_pad)

