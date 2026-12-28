# shellcheck shell=bash
# What a world costs with the heights HEIGHTS=BOTTOM,TOP,HIGHER: three regions are built HIGHER blocks above their usual
# place, then a player stands among them. Part of scripts/e2e.sh; adds a line to build/heights.csv.

table=build/heights.csv
[[ -e $table ]] || echo "bottom,top,higher,seconds_1,tick_1,seconds_2,tick_2,seconds_3,tick_3,seen_mb,tick_ms,heap_mb,process_mb,disk_mb" > "$table"
echo "== a world from $height_bottom to $height_top, built $height_higher higher"
line=$height_bottom,$height_top,$height_higher
for region in 1,1 2,1 1,2; do
    cost=$(build/height_cost "$region" "$height_higher")
    line+=,$cost
done
say_to_server 'forceload remove all'
say_to_server "whitelist add Climber"  # on this throwaway server only
wait_for "Added Climber to the whitelist" 10
scripts/log_in.py $((25565 + run)) Climber 70 > "build/heights-$run-player.txt" 2>&1 &
climber=$!
wait_for "Climber\[.*logged in with entity id" 30
say_to_server "gamemode spectator Climber"
say_to_server "tp Climber 1024 $((200 + height_higher)) 1024"
sleep 45
say_to_server "tick query"
wait_for "Average time per tick" 10
jcmd "$pid" GC.run > /dev/null
heap=$(jstat -gc "$pid" | awk 'NR == 2 { printf "%.0f", ($4 + $6 + $8) / 1024 }')
process=$(awk '/VmRSS/ { printf "%.0f", $2 / 1024 }' "/proc/$pid/status")
tick=$(grep -oE "Average time per tick: [0-9.]+" "$log" | tail -n 1 | grep -oE "[0-9.]+$")
wait "$climber"
seen=$(grep -oE "received [0-9.]+" "build/heights-$run-player.txt" | grep -oE "[0-9.]+")
stop_server
line+=,$seen,$tick,$heap,$process,$(du -sm "$dir/city" | cut -f1)
echo "$line" | tee -a "$table"
