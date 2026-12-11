# Copyright (c) 2015 - 2026 Ember
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at http://mozilla.org/MPL/2.0/.

set(LIBRARY_NAME logger)

set(builtin_themes
    include/logger/posix/themes/Legacy.h
    include/logger/posix/themes/Abyssal.h
    include/logger/posix/themes/Aurora.h
    include/logger/posix/themes/Daybreak.h
    include/logger/posix/themes/Smoky.h
    include/logger/posix/themes/Sahara.h
    include/logger/posix/themes/Regalia.h
    include/logger/posix/themes/Midnight.h
    include/logger/posix/themes/Frost.h
    include/logger/posix/themes/Amber.h
    include/logger/posix/themes/Verdant.h
)

add_library(${LIBRARY_NAME} STATIC
    ${builtin_themes}
    src/FileSink.cpp
    src/SyslogSink.cpp
    src/Logger.cpp
    src/Utility.cpp
    src/Worker.cpp
    src/ConsoleSink.cpp
    src/CommandSink.cpp
    src/posix/TerminalControl.cpp
    src/posix/CommandSink.cpp
    src/GlobalLogger.cpp
    src/ConsoleColour.cpp
    src/detail/PlatformColour.cpp
    src/detail/CommandHistory.cpp
    src/detail/CommandHistoryStore.cpp
    include/logger/LoggerImpl.h
    include/logger/FileSink.h
    include/logger/HelperMacros.h
    include/logger/SyslogSink.h
    include/logger/Worker.h
    include/logger/Logger.h
    include/logger/Sink.h
    include/logger/Utility.h
    include/logger/ConsoleSink.h
    include/logger/CommandSink.h
    include/logger/CommandSink.inl
    include/logger/win32/CommandSink.h
    include/logger/posix/CommandSink.h
    include/logger/posix/TerminalControl.h
    include/logger/posix/Theme.h
    include/logger/posix/Themes.h
    include/logger/Exception.h
    include/logger/FileWrapper.h
    include/logger/Severity.h
    include/logger/GlobalLogger.h
    include/logger/ConsoleColour.h
    include/logger/Colour.h
    include/logger/detail/StreamBuffer.h
    include/logger/detail/PlatformColour.h
    include/logger/ConsoleSinkOptions.h
    include/logger/posix/CommandSinkOptions.h
    include/logger/win32/CommandSinkOptions.h
    include/logger/posix/ThemeUtility.h
    include/logger/posix/Keys.h
    include/logger/detail/CommandHistory.h
    include/logger/detail/CommandHistoryStore.h
)

if(WIN32)
    target_sources(${LIBRARY_NAME} PRIVATE src/win32/CommandSink.cpp)
endif(WIN32)

target_include_directories(${LIBRARY_NAME} PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include ${CMAKE_SOURCE_DIR}/src/libs/shared)
target_link_libraries(${LIBRARY_NAME} PRIVATE thread bprinter PUBLIC asio_impl commands Threads::Threads)
set_target_properties(${LIBRARY_NAME} PROPERTIES FOLDER "Common Libraries")