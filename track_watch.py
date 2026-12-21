"""Tell the renderer which variant the game opened, including shared layouts."""
import ctypes
import os
import struct
from threading import Thread


def start(root):
    marker = root / 'logs/current-route.txt'
    marker.unlink(missing_ok=True)
    if not (root / 'game/revo-line.bin').is_file():
        return
    folders = {}
    libc = ctypes.CDLL(None)
    fd = libc.inotify_init1(os.O_CLOEXEC)
    if fd < 0:
        return
    for path in (root / 'game/Main_release/tracks').iterdir():
        if path.is_dir():
            watch = libc.inotify_add_watch(fd, os.fsencode(path), 0x20)
            if watch >= 0:
                folders[watch] = path.name.lower()
    if not folders:
        os.close(fd)
        return

    def observe():
        last = None
        while True:
            block = os.read(fd, 65536)
            while block:
                wd, _, _, n = struct.unpack_from('iIII', block)
                name = block[16:16+n].rstrip(b'\0').lower()
                block = block[16+n:]
                if wd not in folders or not name.endswith(b'_master_xdata.sbf'):
                    continue
                current = folders[wd]
                if current != last:
                    temp = marker.with_suffix('.tmp')
                    temp.write_text(current, encoding='ascii')
                    temp.replace(marker)
                    last = current

    Thread(target=observe, daemon=True).start()
