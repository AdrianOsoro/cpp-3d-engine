# shellcheck shell=bash
# What regions of the real Victoria cost to build and to keep: COSTS="X,Z X,Z ..." scripts/e2e.sh builds each of them on its
# own; COSTS="X,Z+REACH" builds all round one. With COSTS_PLAYER=SECONDS a player is there meanwhile, for that long. Part of scripts/e2e.sh; one line a region goes into build/costs.csv.

export WORLD=victoria
table=build/costs.csv
echo "region,million_blocks,seconds,worst_tick_ms,kilobytes" > "$table"
measure_server() {
    say_to_server "tick query"
    sleep 1
    jcmd "$pid" GC.run > /dev/null
    echo "after $1 regions: $(grep -oE "Average time per tick: [0-9.]+ms" "$log" | tail -n 1), heap after cleaning $(jstat -gc "$pid" | awk 'NR == 2 { printf "%.0f", ($4 + $6 + $8) / 1024 }') MB, process $(awk '/VmRSS/ { printf "%.0f", $2 / 1024 }' "/proc/$pid/status") MB"
}
measure_server 0
say_to_server 'forceload remove all'
if [[ -n ${COSTS_PLAYER:-} ]]; then
    say_to_server "whitelist add Visitor"  # on this throwaway server only
    wait_for "Added Visitor to the whitelist" 10
    scripts/log_in.py $((25565 + run)) Visitor "$COSTS_PLAYER" > "build/costs-$run-player.txt" 2>&1 &
    visitor=$!
    wait_for "Visitor\[.*logged in with entity id" 30
fi
for place in $COSTS; do
    reach=${place#*+}
    [[ $reach == "$place" ]] && reach=0
    build/city explore --around="${place%+*}" --reach="$reach" 2>&1 | tee "build/costs-$run.txt" | sed -nE '
        /^region/ { s/region ([-0-9,]+):.*/\1/; h }
        /million/ { s/ *([0-9.]+) million blocks in ([0-9.]+) s, slowest tick ([0-9]+) ms/\1,\2,\3/; H; x; s/\n/,/; s/^([-0-9]+),([-0-9]+)/\1_\2/; p }' >> "build/costs-$run.csv"
    measure_server "$(wc -l < "build/costs-$run.csv")"
done
if [[ -n ${visitor:-} ]]; then
    kill -0 "$visitor" || { echo "the player was gone before the end" >&2; false; }
    kill "$visitor"
fi
stop_server
while IFS=, read -r region rest; do
    file=$dir/city/dimensions/minecraft/overworld/region/r.${region/_/.}.mca
    echo "$region,$rest,$(du -k "$file" | cut -f1)" >> "$table"
done < "build/costs-$run.csv"
rm "build/costs-$run.csv"
awk -F, 'NR > 1 { n++; b += $2; s += $3; k += $5; if ($4 > w) w = $4 } END { printf "%d regions: %.1f million blocks, %.1f s and %.2f MB each; worst tick %d ms\n", n, b / n, s / n, k / n / 1024, w }' "$table"
echo "everything else in the world folder: $(($(du -sk "$dir/city" | cut -f1) - $(du -ck "$dir"/city/dimensions/minecraft/overworld/region/*.mca | tail -n 1 | cut -f1))) KB"
