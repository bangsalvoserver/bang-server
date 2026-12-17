include(FindPython3)
find_package(Python3 COMPONENTS Interpreter)
 
set(bang_cards_cpp "${CMAKE_CURRENT_BINARY_DIR}/bang_cards.cpp")
add_custom_command(
    OUTPUT "${bang_cards_cpp}"
    COMMAND ${Python3_EXECUTABLE} parse_bang_cards.py
        bang_cards.yml
        "${bang_cards_cpp}"
    VERBATIM
    DEPENDS
        bang_cards.yml
        sets/base.yml
        sets/dodgecity.yml
        sets/valleyofshadows.yml
        sets/udolistinu.yml
        sets/goldrush.yml
        sets/armedanddangerous.yml
        sets/greattrainrobbery.yml
        sets/highnoon.yml
        sets/fistfulofcards.yml
        sets/wildwestshow_characters.yml
        sets/wildwestshow.yml
        sets/mostwanted.yml
        sets/canyondiablo.yml
        sets/legends_basemod.yml
        sets/legends.yml
        sets/crazy_greygory.yml
        sets/frontier.yml
        parse_bang_cards.py
        cpp_generator.py
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
)
add_library(bang_cards_obj OBJECT "${bang_cards_cpp}")
set_target_properties(bang_cards_obj PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(bang_cards_obj PRIVATE ..)
target_link_libraries(bang_cards_obj PRIVATE banglibs)

target_link_libraries(banggame PRIVATE bang_cards_obj)

set(bot_info_cpp "${CMAKE_CURRENT_BINARY_DIR}/bot_info.cpp")
add_custom_command(
    OUTPUT "${bot_info_cpp}"
    COMMAND ${Python3_EXECUTABLE} parse_bot_info.py
        bot_info.yml
        "${bot_info_cpp}"
    VERBATIM
    DEPENDS
        bot_info.yml
        bot_propics/bot_icon_1.png
        bot_propics/bot_icon_2.png
        bot_propics/bot_icon_3.png
        bot_propics/bot_icon_4.png
        bot_propics/bot_icon_5.png
        bot_propics/bot_icon_6.png
        bot_propics/bot_icon_7.png
        bot_propics/bot_icon_8.png
        bot_propics/bot_icon_9.png
        bot_propics/bot_icon_10.png
        bot_propics/bot_icon_11.png
        bot_propics/bot_icon_12.png
        parse_bot_info.py
        cpp_generator.py
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
)
add_library(bot_info_obj OBJECT "${bot_info_cpp}")
target_include_directories(bot_info_obj PRIVATE ..)
target_link_libraries(bot_info_obj PRIVATE banglibs)

target_link_libraries(bangserver PRIVATE bot_info_obj)

set(bot_settings_cpp "${CMAKE_CURRENT_BINARY_DIR}/bot_settings.cpp")
add_custom_command(
    OUTPUT "${bot_settings_cpp}"
    COMMAND ${Python3_EXECUTABLE} parse_bot_settings.py
        bot_settings.yml
        "${bot_settings_cpp}"
    VERBATIM
    DEPENDS
        bot_settings.yml
        parse_bot_settings.py
        cpp_generator.py
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
)
add_library(bot_settings_obj OBJECT "${bot_settings_cpp}")
set_target_properties(bot_settings_obj PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(bot_settings_obj PRIVATE ..)
target_link_libraries(bot_settings_obj PRIVATE banglibs)

target_link_libraries(banggame PRIVATE bot_settings_obj)