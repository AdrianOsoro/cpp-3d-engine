engine_test(measured_grip_test LINK engine_rigid PARTS summer_tyre dominoes WRONG_PARTS winter_tyre van_tyre small_dominoes dominoes_heard cantilever)
add_failing_test(engine_measured_grip_winter_tyre COMMAND engine_measured_grip_test winter_tyre
  SAYS "winter tyre at 3.6 % slip[^\n]* at 240: +0\\.70[^\n]*WRONG"
  REASON "there is one tyre only, and its stiffness lies between those of a summer and a winter tyre")
add_failing_test(engine_measured_grip_van_tyre COMMAND engine_measured_grip_test van_tyre
  SAYS "van tyre at 23 % slip[^\n]* at 240: +0\\.82[^\n]*WRONG[^\n]*\n[^\n]* at 240: +0\\.76[^\n]*WRONG"
  REASON "there is one tyre only, of a car: it grips best at 12 % slip and lets go of 15 % when it slides; that of a van grips best at 56 % and lets go of 5 %")
add_failing_test(engine_measured_grip_small_dominoes COMMAND engine_measured_grip_test small_dominoes
  SAYS "5 cm, 0.50[^\n]* at 240: +1\\.299[^\n]*WRONG"
  REASON "steps of 1/240 s are for stones of 5 cm what 1/54 s is for those of 1 m: one of the six gaps comes out 2.1 % too fast instead of 2 %, and at 960 steps a second all are right to 0.5 %")
add_failing_test(engine_measured_grip_dominoes_heard COMMAND engine_measured_grip_test dominoes_heard
  SAYS "5 cm, 0.53[^\n]* at 240: +1\\.27[^\n]*WRONG"
  REASON "where the gap is 0.53 the exact solution is 16 % below what was measured as well, since nobody wrote down how thick and how smooth those stones were; the other five are right")
add_failing_test(engine_measured_grip_cantilever COMMAND engine_measured_grip_test cantilever
  SAYS "G = 1,[^\n]* at 240: +0\\.7[^\n]*WRONG"
  REASON "each part of a step hands on what a strip holds against bending only from one point to the next, so one of 40 points is far too limp; with four times as many parts it hangs down by 0.18 and not by 0.72, where 0.125 is right")
set_tests_properties(engine_measured_grip_winter_tyre engine_measured_grip_van_tyre engine_measured_grip_small_dominoes engine_measured_grip_dominoes_heard engine_measured_grip_cantilever PROPERTIES LABELS engine_alone)
