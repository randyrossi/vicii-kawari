#!/bin/bash
#
# Summarize a seed sweep and rank the seeds.
#
# Usage:
#    ../check_sweep.sh            (from inside a run_sweep_#### dir)
#    ./check_sweep.sh             (from the board dir: every run_sweep_* dir)
#    ./check_sweep.sh [-v] DIR... (named sweep dirs, or a single build dir)
#
#    -v   also print the full setup/hold tables for every seed
#
# For each seed this reads outflow/vicii.timing.rpt and reports the worst
# setup and hold slack over all clock pairs.  For DVI variants it also
# reports the clk_dvi_pal -> clk_dvi10x_pal crossing and the 10x clock
# (which includes the TMDS output paths).  See TMDS.md.
#
# A seed is
#    FAIL  if any setup or hold slack is negative, or (DVI only) the
#          clk_dvi_pal -> clk_dvi10x_pal rows are missing from the report
#    THIN  if it passes but the DVI crossing has less than THIN_NS of slack
#    PASS  otherwise
#
# Seeds are listed best first: PASS, then THIN, then FAIL.  Within a group,
# DVI seeds are ordered by crossing margin and then by worst setup slack;
# other variants by worst setup slack.

THIN_NS=0.100
VERBOSE=0

if [ "$1" = "-v" ]; then
   VERBOSE=1
   shift
fi

RPT=outflow/vicii.timing.rpt

# Print one line of fields for a timing report:
#   status dvi cross_su cross_ho x10_su x10_ho worst_su worst_su_pair worst_ho worst_ho_pair margin
summarize()
{
   awk -v thin="$THIN_NS" '
      /^Setup \(Max\) Clock Relationship/ { tbl = "su"; next }
      /^Hold \(Min\) Clock Relationship/  { tbl = "ho"; next }
      /^NOTE:/ || /Clock Relationship Summary \(end\)/ { tbl = "" }
      /^clk_dvi10x_pal / && !tbl { dvi = 1 }
      tbl && NF >= 5 && $1 != "Launch" {
         pair = $1 "->" $2
         slack = $4 + 0
         if (!((tbl) in worst) || slack < worst[tbl]) {
            worst[tbl] = slack
            wpair[tbl] = pair
         }
         if ($1 == "clk_dvi_pal" && $2 == "clk_dvi10x_pal") {
            if (!((tbl) in cross) || slack < cross[tbl]) cross[tbl] = slack
         }
         if ($1 == "clk_dvi10x_pal" && $2 == "clk_dvi10x_pal") {
            if (!((tbl) in x10) || slack < x10[tbl]) x10[tbl] = slack
         }
         rows++
      }
      END {
         if (!rows) { print "NORPT 0 - - - - - - - - -999"; exit }
         status = "PASS"
         margin = worst["su"]
         if (worst["su"] < 0 || worst["ho"] < 0) status = "FAIL"
         if (dvi) {
            if (!("su" in cross) || !("ho" in cross)) {
               status = "FAIL"
               cm = -999
            } else {
               cm = (cross["su"] < cross["ho"]) ? cross["su"] : cross["ho"]
               if (status == "PASS" && cm < thin) status = "THIN"
            }
            margin = cm
         }
         printf "%s %d %s %s %s %s %.3f %s %.3f %s %.3f\n", status, dvi,
            ("su" in cross) ? sprintf("%.3f", cross["su"]) : "MISSING",
            ("ho" in cross) ? sprintf("%.3f", cross["ho"]) : "MISSING",
            ("su" in x10) ? sprintf("%.3f", x10["su"]) : "-",
            ("ho" in x10) ? sprintf("%.3f", x10["ho"]) : "-",
            worst["su"], wpair["su"], worst["ho"], wpair["ho"], margin
      }' "$1"
}

check_dir()
{
   local dir="${1%/}"
   local seeds=()
   local s

   if [ -f "$dir/$RPT" ]; then
      seeds=("$dir")   # a single build dir rather than a sweep
   else
      for s in "$dir"/seed_*; do
         [ -f "$s/$RPT" ] && seeds+=("$s")
      done
   fi

   echo "================================================================"
   echo -n "$dir"
   [ -f "$dir/variant.txt" ] && echo -n "   variant: $(cat "$dir/variant.txt")"
   echo
   echo "================================================================"

   if [ ${#seeds[@]} -eq 0 ]; then
      echo "No seed_*/$RPT found."
      echo
      return
   fi

   # Resource usage is the same for every seed, so show it once.
   local place="${seeds[0]}/outflow/vicii.place.rpt"
   if [ -f "$place" ]; then
      grep -E '^(Clocks|Logic Elements|Memory Blocks|Multipliers):' "$place" | sed 's/^/   /'
      echo
   fi

   local rows=""
   local dvi=0
   local line
   for s in "${seeds[@]}"; do
      line=$(summarize "$s/$RPT")
      [ "$(echo "$line" | cut -d' ' -f2)" = "1" ] && dvi=1
      rows+="$(basename "$s") $line"$'\n'
   done

   # Rank: PASS, THIN, FAIL, NORPT; then margin, then worst setup slack.
   local sorted
   sorted=$(printf "%s" "$rows" | awk '{
         r = ($2 == "PASS") ? 0 : ($2 == "THIN") ? 1 : ($2 == "FAIL") ? 2 : 3
         print r, $0
      }' | sort -k1,1n -k13,13gr -k9,9gr | cut -d' ' -f2-)

   if [ $dvi -eq 1 ]; then
      printf "%-8s %-5s %9s %9s %9s %9s %9s %9s  %s\n" \
         SEED STAT "X-SETUP" "X-HOLD" "10x-SU" "10x-HO" "WORST-SU" "WORST-HO" "WORST SETUP PAIR"
      printf "%s\n" "$sorted" | awk '{
         printf "%-8s %-5s %9s %9s %9s %9s %9s %9s  %s\n", $1, $2, $4, $5, $6, $7, $8, $10, $9 }'
      echo
      echo "   X-SETUP / X-HOLD = clk_dvi_pal -> clk_dvi10x_pal crossing (must be present)"
      echo "   10x-SU / 10x-HO  = clk_dvi10x_pal, includes the TMDS output paths"
   else
      printf "%-8s %-5s %9s %9s  %s\n" SEED STAT "WORST-SU" "WORST-HO" "WORST SETUP PAIR"
      printf "%s\n" "$sorted" | awk '{
         printf "%-8s %-5s %9s %9s  %s\n", $1, $2, $8, $10, $9 }'
   fi
   echo

   local best beststat
   best=$(printf "%s\n" "$sorted" | head -1 | cut -d' ' -f1)
   beststat=$(printf "%s\n" "$sorted" | head -1 | cut -d' ' -f2)
   case "$beststat" in
      PASS) echo "Best seed: $best" ;;
      THIN) echo "Best seed: $best (THIN: DVI crossing has under $THIN_NS ns of slack)" ;;
      *)    echo "No passing seed." ;;
   esac
   echo

   if [ $VERBOSE -eq 1 ]; then
      for s in "${seeds[@]}"; do
         echo "---------------- $(basename "$s") ----------------"
         sed -n '/^Setup (Max) Clock Relationship/,/^NOTE:/p' "$s/$RPT" | grep -v '^NOTE:'
      done
   fi
}

if [ $# -gt 0 ]; then
   DIRS=("$@")
elif [[ "$(basename "$PWD")" == run_sweep_* ]] || [ -f "$RPT" ]; then
   DIRS=(".")
else
   DIRS=(run_sweep_*/)
   if [ ! -d "${DIRS[0]}" ]; then
      echo "No run_sweep_* directories here."
      echo "Usage: $0 [-v] [DIR...]"
      exit 1
   fi
fi

for d in "${DIRS[@]}"; do
   if [ ! -d "$d" ]; then
      echo "$d: not a directory"
      continue
   fi
   if [ "$d" = "." ]; then
      check_dir "$PWD"
   else
      check_dir "$d"
   fi
done
