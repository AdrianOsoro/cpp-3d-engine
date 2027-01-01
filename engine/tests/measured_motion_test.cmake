engine_test(measured_motion_test LINK engine_rigid PARTS slope rolling bounce pendulum pendulum_keeps top sleeping_top brick WRONG_PARTS wide_pendulum middle_axis)
add_failing_test(engine_measured_motion_wide_pendulum COMMAND engine_measured_motion_test wide_pendulum
  SAYS "from 135 degrees[^\n]* at 240: +1\\.51[^\n]*WRONG"
  REASON "the solver is of first order: in each part of a step the hinge takes a little of the speed away, so the swing gets narrower and with that shorter; 0.8 % at 240 steps a second, 0.4 % at 960")
add_failing_test(engine_measured_motion_middle_axis COMMAND engine_measured_motion_test middle_axis
  SAYS "middle axis[^\n]* at 240: +2\\.77[^\n]*WRONG"
  REASON "the spin is worked out anew from the momentum in each part of a step, and the roundings of that all go one way: 0.5 % more energy after 13 s at 240 steps a second, 2 % at 960")
set_tests_properties(engine_measured_motion_wide_pendulum engine_measured_motion_middle_axis PROPERTIES LABELS engine_alone)
