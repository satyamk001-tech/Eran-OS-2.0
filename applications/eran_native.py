"""ctypes bindings to the compiled C engine (native/liberan_native.so)."""
import ctypes
from pathlib import Path


class MemInfo(ctypes.Structure):
    _fields_ = [
        ('mem_total_kib', ctypes.c_uint64),
        ('mem_avail_kib', ctypes.c_uint64),
        ('mem_free_kib', ctypes.c_uint64),
        ('buffers_kib', ctypes.c_uint64),
        ('cached_kib', ctypes.c_uint64),
        ('swap_total_kib', ctypes.c_uint64),
        ('swap_free_kib', ctypes.c_uint64),
    ]


def _load_lib():
    candidates = [
        Path('/usr/lib/x86_64-linux-gnu/liberan_native.so'),
        Path('/usr/share/eran/native/liberan_native.so'),
        Path(__file__).resolve().parents[1] / 'native/liberan_native.so',
    ]
    for path in candidates:
        if path.exists():
            lib = ctypes.CDLL(str(path))
            _configure(lib)
            return lib
    raise RuntimeError('liberan_native.so not found; run "make native" first.')


def _configure(lib):
    c_u64_p = ctypes.POINTER(ctypes.c_uint64)
    c_vp_p = ctypes.POINTER(ctypes.c_void_p)

    lib.eran_free.argtypes = [ctypes.c_void_p]
    lib.eran_free.restype = None

    lib.eran_calc_eval.argtypes = [
        ctypes.c_char_p, ctypes.POINTER(ctypes.c_double), ctypes.c_char_p, ctypes.c_size_t
    ]
    lib.eran_calc_eval.restype = ctypes.c_int

    lib.eran_read_cpu_times.argtypes = [c_u64_p, c_u64_p]
    lib.eran_read_cpu_times.restype = ctypes.c_int

    lib.eran_read_meminfo.argtypes = [ctypes.POINTER(MemInfo)]
    lib.eran_read_meminfo.restype = ctypes.c_int

    lib.eran_read_uptime.argtypes = [ctypes.POINTER(ctypes.c_double), ctypes.c_char_p, ctypes.c_size_t]
    lib.eran_read_uptime.restype = ctypes.c_int

    lib.eran_read_net_stats.argtypes = [c_u64_p, c_u64_p, c_vp_p]
    lib.eran_read_net_stats.restype = ctypes.c_int

    lib.eran_scan_procs.argtypes = [
        ctypes.c_uint64, c_u64_p, c_u64_p, ctypes.c_size_t,
        ctypes.c_int, ctypes.c_long, c_vp_p
    ]
    lib.eran_scan_procs.restype = ctypes.c_int

    lib.eran_scan_mounts.argtypes = [c_vp_p]
    lib.eran_scan_mounts.restype = ctypes.c_int

    for fn in (
        'eran_dev_system_cpu', 'eran_dev_pci_sysfs', 'eran_dev_usb',
        'eran_dev_storage', 'eran_dev_net_sys', 'eran_dev_drm_input', 'eran_dev_modules'
    ):
        f = getattr(lib, fn)
        f.argtypes = [c_vp_p]
        f.restype = ctypes.c_int


_LIB = _load_lib()


def _take_c_str(ptr):
    if not ptr.value:
        return ''
    try:
        return ctypes.string_at(ptr.value).decode('utf-8', 'replace')
    finally:
        _LIB.eran_free(ptr)


def calc_eval(expr: str):
    out = ctypes.c_double()
    err = ctypes.create_string_buffer(128)
    rc = _LIB.eran_calc_eval(expr.encode('utf-8'), ctypes.byref(out), err, len(err))
    if rc != 0:
        msg = err.value.decode('utf-8', 'replace') or 'Unsupported expression'
        raise ValueError(msg)
    val = out.value
    if val.is_integer():
        return int(val)
    return round(val, 12)


def read_cpu_times():
    total = ctypes.c_uint64()
    idle = ctypes.c_uint64()
    if _LIB.eran_read_cpu_times(ctypes.byref(total), ctypes.byref(idle)) != 0:
        raise OSError('Failed to read /proc/stat')
    return total.value, idle.value


def read_meminfo():
    m = MemInfo()
    if _LIB.eran_read_meminfo(ctypes.byref(m)) != 0:
        raise OSError('Failed to read /proc/meminfo')
    return {
        'MemTotal': m.mem_total_kib,
        'MemAvailable': m.mem_avail_kib,
        'MemFree': m.mem_free_kib,
        'Buffers': m.buffers_kib,
        'Cached': m.cached_kib,
        'SwapTotal': m.swap_total_kib,
        'SwapFree': m.swap_free_kib,
    }


def read_uptime():
    up = ctypes.c_double()
    load1 = ctypes.create_string_buffer(32)
    if _LIB.eran_read_uptime(ctypes.byref(up), load1, len(load1)) != 0:
        raise OSError('Failed to read /proc/uptime')
    return up.value, load1.value.decode('utf-8', 'replace')


def read_net_bytes():
    rx = ctypes.c_uint64()
    tx = ctypes.c_uint64()
    ptr = ctypes.c_void_p()
    if _LIB.eran_read_net_stats(ctypes.byref(rx), ctypes.byref(tx), ctypes.byref(ptr)) != 0:
        raise OSError('Failed to read /proc/net/dev')
    text = _take_c_str(ptr)
    ifaces = []
    for line in text.splitlines():
        parts = line.split('\t')
        if len(parts) == 3:
            ifaces.append((parts[0], int(parts[1]), int(parts[2])))
    return rx.value, tx.value, ifaces


def scan_procs(d_total: int, prev_proc_cpu: dict, ncpu: int, page_kb: int):
    n = len(prev_proc_cpu)
    if n > 0:
        pids_arr = (ctypes.c_uint64 * n)(*prev_proc_cpu.keys())
        jiff_arr = (ctypes.c_uint64 * n)(*prev_proc_cpu.values())
    else:
        pids_arr = None
        jiff_arr = None
    ptr = ctypes.c_void_p()
    if _LIB.eran_scan_procs(d_total, pids_arr, jiff_arr, n, ncpu, page_kb, ctypes.byref(ptr)) != 0:
        raise OSError('Failed to scan /proc')
    text = _take_c_str(ptr)
    procs = []
    new_proc_cpu = {}
    for line in text.splitlines():
        cols = line.split('\t')
        if len(cols) != 7:
            continue
        pid = int(cols[0])
        jiff = int(cols[1])
        new_proc_cpu[pid] = jiff
        procs.append((pid, cols[2], cols[3], cols[4], float(cols[5]), int(cols[6])))
    return procs, new_proc_cpu


def scan_mounts():
    ptr = ctypes.c_void_p()
    if _LIB.eran_scan_mounts(ctypes.byref(ptr)) != 0:
        raise OSError('Failed to scan /proc/mounts')
    text = _take_c_str(ptr)
    mounts = []
    for line in text.splitlines():
        cols = line.split('\t')
        if len(cols) == 5:
            mounts.append((cols[0], int(cols[1]), int(cols[2]), cols[3], cols[4]))
    return mounts


def collect_device_text(kind: str) -> str:
    fn = getattr(_LIB, f'eran_dev_{kind}')
    ptr = ctypes.c_void_p()
    if fn(ctypes.byref(ptr)) != 0:
        return ''
    return _take_c_str(ptr)
