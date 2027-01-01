engine_test(measured_motion_test LINK engine_rigid PARTS slope rolling bounce pendulum pendulum_keeps middle_axis top sleeping_top brick WRONG_PARTS wide_pendulum)
add_failing_test(engine_measured_motion_wide_pendulum COMMAND engine_measured_motion_test wide_pendulum
  SAYS "from 135 degrees[^\n]* at 240: +1\\.51[^\n]*WRONG"
  REASON "the solver is of first order: in each part of a step the hinge takes a little of the speed away, so the swing gets narrower and with that shorter; 0.8 % at 240 steps a second, 0.4 % at 960")
set_tests_properties(engine_measured_motion_wide_pendulum PROPERTIES LABELS engine_alone)
