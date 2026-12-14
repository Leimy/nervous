#!/bin/sh
set -eu
erlc +export_all transfer.erl frame_ref.erl && erl +S 1:1 -noshell -eval '
io:format(standard_error, "OTP ~s ~p schedulers ~p~n",
    [erlang:system_info(otp_release), erlang:system_info(emu_flavor),
     erlang:system_info(schedulers_online)]),
[begin frame_ref:trial(R), transfer:trial(main,R) end || R <- lists:seq(0,96)],
halt().' >mac.tsv
