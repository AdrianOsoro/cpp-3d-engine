# Sets NO_CARD if there is no graphics card. Only then may a test skip itself. Whatever else is missing is a failure: a test that
# skips itself where it could run proves nothing, and nobody notices.
# CARD is engine_card_test, which says whether a card can be used: 0 or 77.
execute_process(COMMAND ${CARD} nothing RESULT_VARIABLE card OUTPUT_QUIET ERROR_VARIABLE card_errors)
if(card EQUAL 77)
  set(NO_CARD TRUE)
elseif(NOT card EQUAL 0)
  message(FATAL_ERROR "${CARD}: ${card}\n${card_errors}")
endif()
