# msga_screens_messages on the test fixture (../../../assets), headless. A
# suite of msga_app_tests (../../CMakeLists.txt), one ctest test per case
# group ("image: ...").
target_sources(msga_app_tests PRIVATE test_messages.cpp)
target_link_libraries(msga_app_tests PRIVATE msga_screens_messages msga_app_fake msga_llm_testkit)
foreach(t image grouping dates anchoring actions thread loading selection opening blocks threads audio users rows)
    msga_add_test(messages_${t} COMMAND msga_app_tests test_messages ${t} TZ LABELS messages)
endforeach()
# The fork's: the document viewer's file kinds and Markdown parts.
target_sources(msga_app_tests PRIVATE test_doc_viewer.cpp)
msga_add_test(messages_doc_viewer COMMAND msga_app_tests test_doc_viewer LABELS messages)
target_sources(msga_app_tests PRIVATE test_attachment_fields.cpp)
msga_add_test(messages_attachment_fields COMMAND msga_app_tests test_attachment_fields LABELS messages)
target_sources(msga_app_tests PRIVATE test_media_previews.cpp)
msga_add_test(messages_media_previews COMMAND msga_app_tests test_media_previews LABELS messages)
if(APPLE)
    target_sources(msga_app_tests PRIVATE test_media_viewer.mm)
    set_source_files_properties(test_media_viewer.mm TARGET_DIRECTORY msga_app_tests
        PROPERTIES COMPILE_OPTIONS "-fobjc-arc;-fno-rtti;-fno-exceptions")
    msga_add_test(messages_media_viewer COMMAND msga_app_tests test_media_viewer LABELS messages)
endif()
# The fork's: gaps and text rows' heights follow the text size.
target_sources(msga_app_tests PRIVATE test_text_scaled.cpp)
msga_add_test(messages_text_scaled COMMAND msga_app_tests test_text_scaled LABELS messages)
# The fork's line / whole-message multi-click selection.
target_sources(msga_app_tests PRIVATE test_click_selection.cpp)
msga_add_test(messages_click_selection COMMAND msga_app_tests test_click_selection LABELS messages)

target_sources(msga_app_tests PRIVATE test_empty_picking.cpp)
msga_add_test(messages_empty_picking COMMAND msga_app_tests test_empty_picking LABELS messages)
target_sources(msga_app_tests PRIVATE test_delete_focus.cpp)
msga_add_test(messages_delete_focus COMMAND msga_app_tests test_delete_focus LABELS messages)
# The fork's Download straight into the Downloads folder: names and numbering.
target_sources(msga_app_tests PRIVATE test_download_target.cpp)
msga_add_test(messages_download_target COMMAND msga_app_tests test_download_target LABELS messages)
# The fork's Download feedback: the chip from the click to the result.
target_sources(msga_app_tests PRIVATE test_download_notice.cpp)
msga_add_test(messages_download_notice COMMAND msga_app_tests test_download_notice LABELS messages)
# The fork's play button over a video's thumbnail.
target_sources(msga_app_tests PRIVATE test_play_badge.cpp)
msga_add_test(messages_play_badge COMMAND msga_app_tests test_play_badge LABELS messages)
# The fork's video playback in the file viewer (Linux and Windows).
target_sources(msga_app_tests PRIVATE test_video_stage.cpp)
msga_add_test(messages_video_stage COMMAND msga_app_tests test_video_stage LABELS messages)
# The fork's "Copy to clipboard" in the picture viewers, and its PNG encoder.
target_sources(msga_app_tests PRIVATE test_copy_image.cpp test_hover_reply.cpp)
msga_add_test(messages_copy_image COMMAND msga_app_tests test_copy_image LABELS messages)
# The fork's "Reply in thread" on the hover toolbar.
msga_add_test(messages_hover_reply COMMAND msga_app_tests test_hover_reply LABELS messages)
