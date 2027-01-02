engine_test(measured_motion_test LINK engine_rigid PARTS slope rolling bounce pendulum pendulum_keeps middle_axis top sleeping_top brick WRONG_PARTS wide_pendulum)
add_failing_test(engine_measured_motion_wide_pendulum COMMAND engine_measured_motion_test wide_pendulum
  SAYS "from 135 degrees[^\n]* at 240: +1\\.51[^\n]*WRONG"
  REASON "a joint is a stiff damped spring of 60 Hz, and that gives way a little under the pull of the swing and eats some of its energy, so the swing gets narrower and with that shorter: 0.8 % at 240 steps a second, 0.4 % at 960. Shorter steps do not take that part away; with a joint of 240 Hz about a 25th of the energy lost is left. What such a joint does to long chains has not been tried")
set_tests_properties(engine_measured_motion_wide_pendulum PROPERTIES LABELS engine_alone)
