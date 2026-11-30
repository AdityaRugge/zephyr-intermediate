# L6 latency investigation

## Measurement setup

Both runs used Zephyr 4.4.0 on `qemu_x86/atom`, with the same detector and
workload: eight timer events, a 250 ms event period, a 45,000 us maintenance
busy wait per event, and a 10 ms control response-time limit. Latency is the
elapsed uptime from when the timer queues a control event until the control
thread receives it. Only the thread priorities differ between runs.

## Measured output

| Sequence | Original latency (ms) | Original result | Corrected latency (ms) | Corrected result |
| ---: | ---: | --- | ---: | --- |
| 0 | 40 | miss | 0 | pass |
| 1 | 50 | miss | 0 | pass |
| 2 | 50 | miss | 0 | pass |
| 3 | 40 | miss | 0 | pass |
| 4 | 40 | miss | 0 | pass |
| 5 | 50 | miss | 0 | pass |
| 6 | 50 | miss | 0 | pass |
| 7 | 50 | miss | 0 | pass |
| **Total** | **8 misses** | **8/8** | **0 misses** | **0/8** |

With the original priorities, the mean measured latency was 46.25 ms (40–50 ms
range), exceeding the 10 ms limit for every sequence. After the correction,
all eight measured latencies were 0 ms at the uptime resolution, and there
were no deadline misses.

The captured per-sequence UART output is in
[latency-failing.txt](./captures/latency-failing.txt) and
[latency-corrected.txt](./captures/latency-corrected.txt).
Each miss increments the counter before the warning is rate-limited to at most
one message per second, so the final miss total remains complete.

## Shell thread inspection

The serial shell backend is enabled with `CONFIG_SHELL_BACKEND_SERIAL=y`.
The captured [`kernel thread list`](./captures/thread-list.txt) output was
collected on `qemu_x86/atom`. It reports control at priority 4 and maintenance
at priority 7 (lower numeric values mean higher priority). Both are `pending`
at inspection: control is waiting for a message on its queue, and maintenance
is waiting for its start semaphore.

## CTF trace and root cause

The failing run used `control=7`, `maintenance=4`; the corrected run used
`control=4`, `maintenance=7`. In Zephyr, a lower numeric value means a higher
priority. The original configuration therefore let the background maintenance
thread outrank control. When the timer made both threads ready, maintenance
switched in and entered its 45 ms `k_busy_wait()`. Because that busy wait does
not block, the lower-priority control thread could not run until maintenance
finished, so control missed its 10 ms deadline.

The captured CTF streams and decoded scheduler excerpts are:

- Failing raw stream: [failing-ctf.bin](./captures/failing-ctf.bin)
- Failing decode: [ctf-decoded.txt](./ctf-decoded.txt)
- Corrected raw stream: [corrected-ctf.bin](./captures/corrected-ctf.bin)
- Corrected decode: [corrected-ctf-decoded.txt](./captures/corrected-ctf-decoded.txt)

The decoded excerpts use the Zephyr 4.4.0
[CTF metadata](../zephyr/subsys/tracing/ctf/tsdl/metadata). In the failing
trace, control is made ready at 0.503473 s, maintenance is switched in at
0.504140 s and starts the busy wait at 0.504390 s. Maintenance exits the wait
at 0.549540 s; control is not switched in until 0.549691 s, and the trace
records sequence 0 at 40 ms latency. In the corrected trace, control is
switched in at 0.503916 s and its response event records 0 ms; maintenance
switches in and begins its busy wait only after control blocks.

Changing the priorities fixes the scheduling cause without removing or
shortening maintenance work: the time-critical control thread now runs first,
then yields the CPU by blocking on its queue so maintenance can perform its
background work. The measured result improves from 8/8 deadline misses to
0/8.
