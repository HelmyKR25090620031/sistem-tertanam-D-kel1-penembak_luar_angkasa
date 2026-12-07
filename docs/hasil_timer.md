cat > docs/hasil_timer.md <<'EOF'
# Hasil uji periferal timer siklus

Perintah:  make sim APP=timer_test CHECK_TIMER=true FRAMES=3

| Pengujian | Nilai 7-segment | Siklus per frame | Harapan | Status |
|---|---|---|---|---|
| Simulasi GHDL | 26249 (heksa 6689) | sekitar 419.984 (26249 x 16) | sekitar 420.000 (800 x 525) | LULUS |

Keluaran testbench:
timer_check: seg7 = 26249 (harapan 26000..26500) -> siklus/frame ~ 419984
timer_check: TIMER LULUS

Bukti: docs/foto/timer_sim_terminal.png, docs/foto/timer_sim_frame.png
EOF