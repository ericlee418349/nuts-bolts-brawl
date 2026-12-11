add_executable(po_game main.cpp draw.cpp)
target_link_libraries(po_game PRIVATE po_engine)
po_set_warnings(po_game)

if(CMAKE_SYSTEM_NAME STREQUAL "iOS")
    # An iOS app is a bundle with an Info.plist. SDL3 supplies the UIApplication entry point
    # through SDL_main.h, which main.cpp includes.
    set_target_properties(po_game PROPERTIES
        MACOSX_BUNDLE TRUE
        MACOSX_BUNDLE_INFO_PLIST ${CMAKE_CURRENT_SOURCE_DIR}/ios/Info.plist.in
        MACOSX_BUNDLE_GUI_IDENTIFIER "${PO_IOS_BUNDLE_ID}"
        MACOSX_BUNDLE_BUNDLE_NAME "ProstheticOlympics"
        MACOSX_BUNDLE_SHORT_VERSION_STRING "0.1.0"
        MACOSX_BUNDLE_BUNDLE_VERSION "1"
        XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER "${PO_IOS_BUNDLE_ID}"
        XCODE_ATTRIBUTE_TARGETED_DEVICE_FAMILY "1,2") # iPhone and iPad
endif()
