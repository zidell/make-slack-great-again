# msga_screens_shell: whole shells on the test fixture (../../../assets).
# Suites of msga_app_tests (../../CMakeLists.txt), one ctest test each.
target_link_libraries(msga_app_tests PRIVATE msga_screens_shell msga_app_fake msga_llm_testkit)

# Headless plat, a pinned zone, and a throwaway HOME/XDG so the tests never
# touch the user's settings or font index cache.
set(_home "${CMAKE_CURRENT_BINARY_DIR}/test-home")
foreach(s shell shortcuts pages shell_ui agents agent_ui links_ui channel_tint thread_resize outgoing_fence)
    target_sources(msga_app_tests PRIVATE test_${s}.cpp)
endforeach()
msga_add_test(shell_tests COMMAND msga_app_tests test_shell TZ HOME ${_home} LABELS shell)
msga_add_test(shortcut_tests COMMAND msga_app_tests test_shortcuts TZ HOME ${_home} LABELS shell)
msga_add_test(pages_tests COMMAND msga_app_tests test_pages TZ HOME ${_home} LABELS shell)
msga_add_test(shell_ui_tests COMMAND msga_app_tests test_shell_ui TZ HOME ${_home} LABELS shell)
msga_add_test(agent_tests COMMAND msga_app_tests test_agents TZ HOME ${_home} LABELS shell)
msga_add_test(agent_ui_tests COMMAND msga_app_tests test_agent_ui TZ HOME ${_home} LABELS shell)
msga_add_test(links_ui_tests COMMAND msga_app_tests test_links_ui TZ HOME ${_home} LABELS shell)
msga_add_test(channel_tint_tests COMMAND msga_app_tests test_channel_tint TZ HOME ${_home} LABELS shell)

# Its own throwaway HOME: it writes a launcher entry and a socket there.
target_sources(msga_app_tests PRIVATE test_identity.cpp)
msga_add_test(identity_tests COMMAND msga_app_tests test_identity
    HOME ${CMAKE_CURRENT_BINARY_DIR}/test-home-identity LABELS shell)

# The fork's: Ctrl +/- re-measures the sidebar rows and conversation tabs.
target_sources(msga_app_tests PRIVATE test_text_size.cpp)
msga_add_test(text_size_tests COMMAND msga_app_tests test_text_size TZ HOME ${_home} LABELS shell)

# Fork: the idle conversation keeps its composer ready for native IME input.
target_sources(msga_app_tests PRIVATE test_composer_focus.cpp)
msga_add_test(composer_focus_tests COMMAND msga_app_tests test_composer_focus TZ HOME ${_home} LABELS shell)
msga_add_test(thread_resize_tests COMMAND msga_app_tests test_thread_resize TZ HOME ${_home} LABELS shell)
target_sources(msga_app_tests PRIVATE test_attachment_viewer.cpp)
msga_add_test(attachment_viewer_tests COMMAND msga_app_tests test_attachment_viewer TZ HOME ${_home} LABELS shell)
target_sources(msga_app_tests PRIVATE test_attachment_drop.cpp)
msga_add_test(attachment_drop_tests COMMAND msga_app_tests test_attachment_drop TZ HOME ${_home} LABELS shell)
msga_add_test(outgoing_fence_tests COMMAND msga_app_tests test_outgoing_fence TZ HOME ${_home} LABELS shell)
