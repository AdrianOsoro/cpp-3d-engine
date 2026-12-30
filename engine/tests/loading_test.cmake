engine_test(loading_test PARTS given_up ahead_first to_and_fro drive slow_machine little_memory_standing little_memory_driving cover_and_seams edge_and_damage casters all_at_once threads slow_looks says_when_all_is_there says_so_without_room)
# These take longest, so they begin first when several run at once. The numbers only say the order.
set_tests_properties(engine_loading_little_memory_standing engine_loading_little_memory_driving PROPERTIES COST 1000)
set_tests_properties(engine_loading_drive PROPERTIES COST 500)
