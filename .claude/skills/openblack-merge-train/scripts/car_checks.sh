# The checks, the PR and the merge of one car. batch.sh and car_finish.sh source this file in the car's worktree,
# with N, NAME, WT, IN, OUT and GAMES set.
[ ${#IN[@]} -gt 0 ] || { echo "STOP: nothing merged"; exit 1; }
# Each lane of the car must be in the car: a merge that git refused can leave a lane out with no other sign
for car in "${IN[@]}"; do
  git merge-base --is-ancestor "$R/${car#*:}" HEAD || { echo "STOP: ${car#*:} is not in the car (its merge did not finish): nothing was built"; exit 25; }
done
[ -z "$(git rev-parse -q --verify MERGE_HEAD)" ] || { echo "STOP: a merge is still open in $WT: nothing was built"; exit 25; }
if [ -f src/Debug/TestbedScenarioRegistry.h ]; then
  python "$HERE/fix_kind_names.py" . || { echo "STOP: testbed kinds and names differ"; exit 3; }
  [ -n "$(git status --porcelain src/Debug/TestbedScenarioRegistry.cpp)" ] && git commit -qam "Testbed: the command names array holds every command after the merge"
fi
echo "--- format (clang-format 17 on every changed C++ file, ruff on every changed Python file)"; bash "$HERE/format_check.sh" "$WT" </dev/null || { echo "STOP: format: a changed C++ file is not clang-format 17 clean, a changed Python file is not ruff clean, or clang-format 17 or uv is missing (see the lines above)"; exit 21; }
extra_check start "$WT" "$NAME"
if [ -f tools/build/check_draw_order.py ]; then echo "--- draw order"; python tools/build/check_draw_order.py || { echo "STOP: two random draws in no fixed order (tools/build/check_draw_order.py)"; exit 13; }; fi
echo "--- configure"; $OB configure --fresh > car-cfg.log 2>&1 || { tail -20 car-cfg.log; echo "STOP: configure"; exit 4; }
WEB=$OB_BUILDS/prm-wtb$NAME-web
# A change to src/Web, or to a file that only the web build compiles (WEB_ONLY_FILES of tidy_gate.py), needs the web
# build's compile database for the tidy step: configure the web build now (only then).
# The web check below builds in the same folder, so this configure is not paid twice.
if [ -n "$(git diff --name-only "$R/$M"...HEAD -- src/Web src/Common/BrowserErrorReports.cpp src/Common/BrowserErrorReports.h </dev/null)" ]; then
  echo "--- web configure (ob-web, for the tidy step: a file of the web build changed)"
  bash "${OB_WEB_TOOL:-$(dirname "${OB_BUILD_TOOL:?}")/ob-web}" configure --worktree "$WT" --build-dir "$WEB" --config Release > car-web-cfg.log 2>&1 || { tail -20 car-web-cfg.log; echo "STOP: web configure (needed by the tidy step)"; exit 4; }
fi
echo "--- tidy (clang-tidy 17, changed lines)"; bash "$HERE/tidy_check.sh" "$WT" "$($OB dir)" "$WEB" </dev/null || { s=$?; [ $s = 23 ] && echo "STOP: tidy: a changed line has a clang-tidy 17 finding, or a NOLINT without a check name or a reason (see the lines above)" || echo "STOP: tidy: the check cannot run (clang-tidy 17 or compile_commands.json is missing, or a file timed out)"; exit $s; }
echo "--- debug"; $OB build > car-dbg.log 2>&1 || { grep -E "error|warning" car-dbg.log | head; echo "STOP: debug build"; exit 5; }
dw=$(warnings car-dbg.log); echo "debug warnings: $dw"
echo "--- relwdi"; $OB build --config RelWithDebInfo > car-rel.log 2>&1 || { grep -E "error|warning" car-rel.log | head; echo "STOP: relwdi build"; exit 6; }
rw=$(warnings car-rel.log); echo "relwdi warnings: $rw"
echo "--- ship build (developer tools OFF): openblack and openblack-server"; SHIP=$OB_BUILDS/prm-wtb$NAME-ship
OB_CMAKE_ARGS="-DOPENBLACK_DEVELOPER_TOOLS=OFF" $OB configure --fresh --build-dir "$SHIP" > car-ship-cfg.log 2>&1 || { tail -20 car-ship-cfg.log; echo "STOP: ship configure"; exit 17; }
OB_CMAKE_ARGS="-DOPENBLACK_DEVELOPER_TOOLS=OFF" $OB build --build-dir "$SHIP" openblack openblack-server > car-ship.log 2>&1 || { grep -E "error|warning" car-ship.log | head; echo "STOP: ship build (developer tools OFF)"; exit 17; }
echo "ship warnings: $(warnings car-ship.log)"
echo "--- linux gcc 13 server build (WSL; train.linuxGccServer, off by default; skipped on Linux)"
bash "$HERE/linux_gcc_server.sh" "$WT" > car-gcc.log 2>&1 </dev/null || { tail -30 car-gcc.log; echo "STOP: openblack-server does not build on Linux GCC 13 (car-gcc.log)"; exit 19; }
grep -E "^gcc: (skipped|openblack-server builds|[0-9]+ after)" car-gcc.log
echo "--- test"; $OB test > car-test.log 2>&1
tests=$(grep -m1 -E 'tests passed, [0-9]+ tests failed out of [0-9]+' car-test.log); echo "$tests"
flaky=""
if ! echo "$tests" | grep -q '100% tests passed'; then
  failed=$(grep -E '^\s+[0-9]+ - test_[A-Za-z0-9_]+ \(Failed\)' car-test.log | sed -E 's/.* - (test_[A-Za-z0-9_]+) .*/\1/')
  ok=1
  # A test that failed under machine load must pass 3 of 3 alone, else the car stops
  for t in $failed; do for i in 1 2 3; do $OB test -R "^$t\$" 2>&1 | grep -q '100% tests passed' || ok=0; done; done
  if [ -n "$failed" ] && [ $ok = 1 ]; then flaky=$(echo $failed | tr ' ' ','); else echo "STOP: tests failed: $failed"; exit 7; fi
fi
echo "--- full test program in one process, then shuffled (test order leaks)"; bd=$($OB dir); tp=$(test_program "$bd")
# The five small-land player tests take 3 to 16 minutes each in Debug. ctest runs them in Debug (shards test_landgen_players_1 to 8) and
# the RelWithDebInfo step runs them again, so the two direct runs leave them out. Every other test stays in. The list must match 5 tests.
slow_lands='LandgenPlayers.ThePathsJoinTheStartsOfEachSmallLandForTwoPlayers:LandgenPlayers.ThePathsJoinTheStartsOfEachSmallLandForThreePlayers:LandgenPlayers.ThePathsJoinTheStartsOfEachSmallLandForFourPlayers:LandgenPlayers.EachTownOfAPlayerHasAllTheBuildingsOfItsSkirmishTown:LandgenPlayers.EachSmallHashLandGetsAStartForEachPlayer'
slow_found=$(cd "$bd/test" && "$tp" --gtest_list_tests --gtest_filter="$slow_lands" 2>/dev/null | grep -c '^  ')
[ "$slow_found" = 5 ] || { echo "STOP: the slow landgen player test list matches $slow_found tests, not 5 (a test was renamed: update slow_lands in car_checks.sh)"; exit 14; }
(cd "$bd/test" && "$tp" --gtest_filter="-$slow_lands" > "$WT/car-full.log" 2>&1 && "$tp" --gtest_filter="-$slow_lands" --gtest_shuffle --gtest_random_seed=1 > "$WT/car-shuffle.log" 2>&1) || { grep -E "FAILED  \]|Assertion" "$WT/car-full.log" "$WT/car-shuffle.log" | head; echo "STOP: the full openblack_tests run (plain or shuffled) failed: a test leaks state into a later test"; exit 14; }
echo "--- relwdi oracle, bit and landgen player tests"; $OB test -C RelWithDebInfo -R "oracle|x87|sweep|bit|landgen_players" > car-reltest.log 2>&1; grep -m1 -E "tests passed, [0-9]+ tests failed" car-reltest.log; grep -q "100% tests passed" car-reltest.log || { echo "STOP: relwdi oracle, bit or landgen player tests failed"; exit 12; }
echo "--- net_check mpm_3p_1, 3 clients"; bash "$HERE/nc3_check.sh" "$WT" "$($OB dir)" > car-nc3.log 2>&1 </dev/null || { cat car-nc3.log; echo "STOP: mpm_3p_1 3-client net_check failed (a slot parted, a client resumed or an expect was missed)"; exit 15; }
case "$(echo "$OB_AI_SOAK" | tr 'A-Z' 'a-z')" in
  true | 1 | yes | on)
    # A report only: the result goes to the car log and the step never stops the car
    echo "--- ai soak (a report; train.aiSoak; never stops the car)"
    bash "$HERE/ai_soak_car.sh" "$WT" "$($OB dir)/bin/RelWithDebInfo" > car-aisoak.log 2>&1 </dev/null; asc=$?
    tail -4 car-aisoak.log; echo "ai soak exit: $asc (a report; the car goes on)" ;;
  *) echo "--- ai soak (train.aiSoak is off)" ;;
esac
echo "--- web check (one Release web build, Land 1 on WebGPU in headless Chrome)"
bash "$HERE/web_check.sh" "$WT" "$WEB" "$P/carlogs/batch$NAME-web" > car-web.log 2>&1 </dev/null || { tail -25 car-web.log; echo "STOP: web check failed: the land did not draw or the console has a fault on WebGPU ($P/carlogs/batch$NAME-web, $WEB stays for a look)"; exit 18; }
grep -E "^web (build|gate|check):" car-web.log; rm -rf "$WEB"
if [ -n "$OB_EXTRA_CHECK" ]; then echo "--- extra check (train.extraCheck)"; extra_check report "$WT" "$NAME" || { echo "STOP: extra check failed"; exit 15; }; fi
[ "$dw" = 0 ] && [ "$rw" = 0 ] || { echo "STOP: warnings"; exit 8; }
count=$(echo "$tests" | sed -E 's/.*out of ([0-9]+).*/\1/')
for f in car-*.log; do mv "$f" "$P/carlogs/batch$NAME-$f"; done
OPENBLACK_UPDATE_INSPECTOR_QUERIES=1 $OB test -R '^test_inspector_systems$' 2>&1 | grep "tests passed"
python tools/inspector/generate_component_fields.py >/dev/null 2>&1
if [ -n "$(git status --porcelain)" ]; then
  git add -u && git commit -q -m "Inspector: regenerate the catalogue and component fields"
fi
cd "$OB_MAIN_CHECKOUT" && git fetch -q $R
git -C "$WT" merge-base --is-ancestor $R/$M HEAD || { echo "STOP: $M moved during the build"; exit 9; }
git -C "$WT" push -q $R HEAD:refs/heads/batch-$NAME-pr
car=$(git -C "$WT" rev-parse --short=9 HEAD)
body=$P/prs/batch-$NAME.md
{
  echo "Merge train $N: batch $NAME, ${#IN[@]} lanes merged together into one car ($car), built and tested once."
  echo
  game_line batch
  echo
  echo "Train car (local checks): Debug and RelWithDebInfo builds with 0 warnings; full ctest $count/$count${flaky:+ ($flaky failed once under machine load in the full run and passed 3 of 3 alone)}."
  [ ${#OUT[@]} -gt 0 ] && { echo; echo "Left for the next batch (conflicts): ${OUT[*]}"; }
  for c in "${IN[@]}"; do
    s=${c%%:*}
    echo; echo "---"; echo
    # A batch of Creature Isle can also hold lanes of the base game, so each lane tells its game
    [ -z "$(game_mark)" ] || { game_line "$c"; echo; }
    if [ -f "$P/prs/$s.md" ]; then
      sed -e "s/^Merge train {N}: /### /" -e "s/{CAR}/$car/" -e "s#{TESTS}#$count/$count (in this batch)#" -e '/Generated with \[Claude Code\]/d' "$P/prs/$s.md"
    else
      echo "### ${c#*:} (no PR body in prs/$s.md)"
    fi
  done
} > "$body"
titles=$(for c in "${IN[@]}"; do echo -n "${c#*:}, "; done | sed 's/, $//')
url=$(gh pr create -R "$OB_GITHUB_REPO" --base $M --head batch-$NAME-pr --title "Merge train $N$(game_mark): batch $NAME ($titles)" --body-file "$body") || { echo "STOP: pr create failed"; exit 10; }
sleep 5
gh pr merge "$url" -R "$OB_GITHUB_REPO" --merge || { echo "STOP: merge failed ($url)"; exit 11; }
git fetch -q $R && git merge --ff-only -q $R/$M
# The game of the new main branch goes into the master store (ob-build store), so the next car's before and after
# check takes it from there and does not build the old main branch again. The merge commit has the tree of the car but
# its own build id, and the server refuses a client with another build id. So the car's worktree moves to the merge
# commit and the game and the server build again first: only the build id compiles, then the two programs link.
sl="$P/carlogs/batch$NAME-store.log"
{ git -C "$WT" merge --ff-only -q $R/$M && $OB build --worktree "$WT" --config RelWithDebInfo openblack openblack-server &&
  $OB store --worktree "$WT" --config RelWithDebInfo $R/$M && $OB store-check --config RelWithDebInfo $R/$M; } > "$sl" 2>&1 &&
  echo "STORED $(git rev-parse --short=9 $R/$M) in the master store, with its own build id" || echo "note: the new $M is not in the master store ($sl)"
echo "MERGED $N batch $NAME $url car $car ($count tests): ${IN[*]}"
[ -n "$OB_LEAD_LOG" ] && echo "- MERGED $url (train $N$(game_mark), batch $NAME: ${IN[*]}; car $car $count/$count${flaky:+, flaky $flaky}; left out: ${OUT[*]:-none}), main ff'd $(git rev-parse --short=9 $R/$M)." >> "$OB_LEAD_LOG"
[ ${#OUT[@]} -gt 0 ] && echo "LEFT OUT: ${OUT[*]}"
echo "BATCH DONE"
