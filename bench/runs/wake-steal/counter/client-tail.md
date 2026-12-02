# Late issue and lane queues in the two slow 450/s counter trials

Block 12 mostly accumulated time before the producer issued the requests. Block 23 had a longer pause in issuance, followed by a burst that took both client lanes time to drain. The client recorded every timestamp. All four trials passed the existing journal audit.

## Same request IDs with assistance on and off

Select every request that took over 20 ms end to end in the enabled trial, then look up those exact IDs in its disabled control. Block 12 contributes IDs 403–418. Block 23 contributes IDs 365–402 and 404. No request in either control exceeded 20 ms. The table gives arithmetic means in milliseconds per selected request. Selecting the two extreme trials and their slow requests makes this a description of these episodes only.

| Block and policy | IDs | Issued late | In lane before dispatch | Of lane time, earlier call in flight | Own dispatch to reply | End to end |
|---|---:|---:|---:|---:|---:|---:|
| 12, on | 16 | 22.68 | 6.06 | 4.74 | 4.14 | 32.88 |
| 12, off | 16 | 3.34 | 1.09 | 1.02 | 1.75 | 6.17 |
| 23, on | 39 | 28.48 | 21.05 | 18.79 | 1.77 | 51.30 |
| 23, off | 39 | 2.77 | 0.89 | 0.85 | 1.67 | 5.34 |

The three additive intervals are scheduled slot to issuance, issuance to dispatch, and dispatch to the client's receipt of the reply. Each lane permits one outstanding call. For each request, intersect its pre-dispatch interval with the dispatch-to-receipt intervals of **all earlier requests on its own lane**. Their nonoverlapping sum gives the earlier-call column. The rest of lane time includes gaps between earlier calls and the time from the last earlier reply until dispatch. A reply timestamp records when the client handled the reply, so this accounting includes any client delay in observing it.

## How the episodes unfolded

In block 12, calls 403 and 404 took 34.6 and 17.0 ms from dispatch to reply. The producer left 27.51 ms between issuing 404 and 405 (0.58 ms in the control), then issued 405–422 in 0.22 ms. Both lanes still had calls outstanding when issuance resumed. Fourteen of the 16 selected requests were issued with an earlier call in flight on their lane, compared with ten in the control. Of the 26.71 ms mean excess end-to-end time, 19.34 ms came before issuance, 4.97 ms accumulated in the lane, and 2.40 ms followed dispatch.

In block 23, the issue gap from 364 to 365 was 69.79 ms (0.61 ms in the control). Both earlier replies had already been observed **67.84 ms before** 365 was issued. The producer then issued 32 requests, 365–396, in 2.02 ms. As the issue delay fell, the queue grew. Request 365 was 67.6 ms late and spent about 0.1 ms queued. By request 396, issue was only 0.7 ms late and the lane wait was 35.4 ms. Thirty-seven of the 39 selected requests were issued with an earlier call in flight, compared with 21 in the control. Of the 45.97 ms mean excess, 25.71 ms came before issuance, 20.15 ms accumulated in the lane, and 0.11 ms followed dispatch.

Across **all 480 requests** in each trial, mean late issue / lane wait / own dispatch-to-reply times were 3.24 / 1.14 / 1.74 ms (block 12 enabled) versus 2.67 / 0.87 / 1.70 ms (control), and 4.72 / 2.75 / 1.64 ms (block 23 enabled) versus 2.46 / 0.88 / 1.76 ms (control). The timestamps establish the order of events. They cannot distinguish an application scheduling delay, a delayed client clock read, or time the VM spent off CPU.

Unpack [the 450/s samples](samples-450.tgz) and run [client-tail.py](client-tail.py) with the unpacked directory, [counter-load-report.py](../../../counter-load-report.py) and an output CSV path as arguments. The CSV contains the four timestamp boundaries and derived durations in nanoseconds for every request in the four audited trials.
