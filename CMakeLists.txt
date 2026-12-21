cmake_minimum_required(VERSION 3.21)
project(MiniCRM VERSION 1.0.0 LANGUAGES CXX)

find_package(Qt6 6.4 REQUIRED COMPONENTS Core Gui Widgets Sql Network Concurrent)
qt_standard_project_setup()
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTOMOC ON)

qt_add_executable(MiniCRM WIN32
    src/main.cpp src/mainwindow.cpp src/mainwindow.h
    src/adminsettings.cpp src/adminsettings.h
    src/client.cpp src/client.h src/validator.cpp src/validator.h
    src/clientfilters.h src/clientordersdialog.cpp src/clientordersdialog.h
    src/itemmodel.cpp src/itemmodel.h src/itemdelegate.cpp src/itemdelegate.h
    src/orderchartwidget.cpp src/orderchartwidget.h
    src/orderforecast.cpp src/orderforecast.h
    src/chart_explanation.cpp src/chart_explanation.h
    src/help_chat.cpp src/help_chat.h src/help_knowledge.cpp src/help_knowledge.h
    src/clientsegmentation.cpp src/clientsegmentation.h src/clientsegmentationwidget.cpp
    src/orderactivitymodel.cpp src/orderactivitymodel.h
    src/phoneinputfilter.cpp src/phoneinputfilter.h
    src/loadingspinner.cpp src/loadingspinner.h
    src/animatedinputdialog.cpp src/animatedinputdialog.h
    src/savenotification.cpp src/savenotification.h
    src/clientimporter.cpp src/clientimporter.h
    src/filemanagerwidget.cpp src/filemanagerwidget.h
    src/databasetab.cpp src/databasetab.h src/postgresstartup.h
    src/protocol.cpp src/protocol.h src/udpchat.cpp src/udpchat.h
    src/apiclient.cpp src/apiclient.h src/networktab.cpp src/networktab.h
    src/exchangerateswidget.cpp src/exchangerateswidget.h src/currencyamount.h
    src/clientexchange.cpp src/clientexchange.h src/logger.cpp src/logger.h
)
get_target_property(MINICRM_UI_SOURCES MiniCRM SOURCES)
list(REMOVE_ITEM MINICRM_UI_SOURCES src/main.cpp)
qt_add_resources(MiniCRM "activity_model" PREFIX "/segmentation" FILES models/order-activity-model.json)
qt_add_resources(MiniCRM "user_help" PREFIX "/help" FILES docs/user-guide.md)
qt_add_resources(MiniCRM "app_icon" PREFIX "/" FILES assets/MiniCRM.png)
if(WIN32)
    enable_language(RC)
    target_sources(MiniCRM PRIVATE assets/minicrm.rc)
    target_include_directories(MiniCRM PRIVATE assets)
endif()
target_compile_features(MiniCRM PRIVATE cxx_std_17)
target_compile_definitions(MiniCRM PRIVATE QT_MESSAGELOGCONTEXT)
target_link_libraries(MiniCRM PRIVATE Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Sql Qt6::Network Qt6::Concurrent)
if(MSVC)
    target_compile_options(MiniCRM PRIVATE /utf-8)
endif()
if(WIN32)
    target_link_libraries(MiniCRM PRIVATE bcrypt crypt32)
endif()
install(TARGETS MiniCRM RUNTIME DESTINATION bin)


include(CTest)
if(BUILD_TESTING)
    add_executable(minicrm_workspace_test tests/workspace_test.cpp ${MINICRM_UI_SOURCES})
    qt_add_resources(minicrm_workspace_test "workspace_icon" PREFIX "/" FILES assets/MiniCRM.png)
    target_include_directories(minicrm_workspace_test PRIVATE src)
    target_compile_features(minicrm_workspace_test PRIVATE cxx_std_17)
    target_link_libraries(minicrm_workspace_test PRIVATE Qt6::Core Qt6::Widgets Qt6::Sql Qt6::Network Qt6::Concurrent)
    if(MSVC)
        target_compile_options(minicrm_workspace_test PRIVATE /utf-8)
    endif()
    if(WIN32)
        target_link_libraries(minicrm_workspace_test PRIVATE bcrypt crypt32)
    endif()
    add_test(NAME minicrm_workspace COMMAND minicrm_workspace_test)
    set_tests_properties(minicrm_workspace PROPERTIES TIMEOUT 20)
    if(WIN32)
        # Native font metrics, but the test window uses WA_DontShowOnScreen.
        set_tests_properties(minicrm_workspace PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=windows")
    else()
        set_tests_properties(minicrm_workspace PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    endif()
    if(WIN32 AND CMAKE_VERSION VERSION_GREATER_EQUAL 3.22)
        set_tests_properties(minicrm_workspace PROPERTIES
            ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:$<TARGET_FILE_DIR:Qt6::Core>")
    endif()
    add_executable(network_chat_test tests/network_chat_test.cpp
        src/networktab.cpp src/networktab.h src/udpchat.cpp src/udpchat.h src/protocol.cpp)
    target_include_directories(network_chat_test PRIVATE src)
    target_compile_features(network_chat_test PRIVATE cxx_std_17)
    target_link_libraries(network_chat_test PRIVATE Qt6::Widgets Qt6::Network)
    if(MSVC)
        target_compile_options(network_chat_test PRIVATE /utf-8)
    endif()
    add_test(NAME network_chat_by_nickname COMMAND network_chat_test)
    if(WIN32)
        set_tests_properties(network_chat_by_nickname PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=windows" TIMEOUT 20)
        if(CMAKE_VERSION VERSION_GREATER_EQUAL 3.22)
            set_tests_properties(network_chat_by_nickname PROPERTIES
                ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:$<TARGET_FILE_DIR:Qt6::Core>")
        endif()
    else()
        set_tests_properties(network_chat_by_nickname PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 20)
    endif()
    add_executable(validator_test tests/validator_test.cpp src/validator.cpp src/validator.h)
    target_compile_features(validator_test PRIVATE cxx_std_17)
    target_include_directories(validator_test PRIVATE src)
    target_link_libraries(validator_test PRIVATE Qt6::Core)
    if(MSVC)
        target_compile_options(validator_test PRIVATE /utf-8)
    endif()
    foreach(case blank_name missing_contact email_without_phone)
        add_test(NAME validator_${case} COMMAND validator_test ${case})
        set_tests_properties(validator_${case} PROPERTIES LABELS validator)
    endforeach()
    add_executable(clientsegmentation_test tests/clientsegmentation_test.cpp
        src/clientsegmentation.cpp src/clientsegmentationwidget.cpp src/orderactivitymodel.cpp)
    qt_add_resources(clientsegmentation_test "activity_model_test" PREFIX "/segmentation" FILES models/order-activity-model.json)
    if(MSVC)
        target_compile_options(clientsegmentation_test PRIVATE /utf-8)
    endif()
    target_compile_features(clientsegmentation_test PRIVATE cxx_std_17)
    target_include_directories(clientsegmentation_test PRIVATE src)
    target_link_libraries(clientsegmentation_test PRIVATE Qt6::Widgets)
    add_executable(orderforecast_test tests/orderforecast_test.cpp
        src/orderchartwidget.cpp src/orderchartwidget.h src/orderforecast.cpp)
    target_compile_features(orderforecast_test PRIVATE cxx_std_17)
    target_include_directories(orderforecast_test PRIVATE src)
    target_link_libraries(orderforecast_test PRIVATE Qt6::Widgets)
    if(MSVC)
        target_compile_options(orderforecast_test PRIVATE /utf-8)
    endif()
    add_executable(chart_explanation_test tests/chart_explanation_test.cpp
        src/chart_explanation.cpp src/orderchartwidget.cpp src/orderchartwidget.h src/orderforecast.cpp)
    target_compile_features(chart_explanation_test PRIVATE cxx_std_17)
    target_include_directories(chart_explanation_test PRIVATE src)
    target_link_libraries(chart_explanation_test PRIVATE Qt6::Widgets Qt6::Network)
    if(MSVC)
        target_compile_options(chart_explanation_test PRIVATE /utf-8)
    endif()
    add_executable(help_chat_test tests/help_chat_test.cpp src/help_chat.cpp src/help_knowledge.cpp)
    qt_add_resources(help_chat_test "user_help_test" PREFIX "/help" FILES docs/user-guide.md)
    target_compile_features(help_chat_test PRIVATE cxx_std_17)
    target_include_directories(help_chat_test PRIVATE src)
    target_link_libraries(help_chat_test PRIVATE Qt6::Widgets Qt6::Network)
    if(MSVC)
        target_compile_options(help_chat_test PRIVATE /utf-8)
    endif()
    add_executable(exchange_rates_test tests/exchange_rates_test.cpp src/exchangerateswidget.cpp
        src/apiclient.cpp src/apiclient.h src/orderchartwidget.cpp src/orderchartwidget.h src/orderforecast.cpp)
    target_compile_features(exchange_rates_test PRIVATE cxx_std_17)
    target_include_directories(exchange_rates_test PRIVATE src)
    target_link_libraries(exchange_rates_test PRIVATE Qt6::Widgets Qt6::Network)
    if(MSVC)
        target_compile_options(exchange_rates_test PRIVATE /utf-8)
    endif()
    add_test(NAME exchange_rates COMMAND exchange_rates_test)
    add_test(NAME help_chat COMMAND help_chat_test)
    add_test(NAME chart_explanation COMMAND chart_explanation_test)
    add_test(NAME orderforecast COMMAND orderforecast_test)
    add_test(NAME clientsegmentation COMMAND clientsegmentation_test)

    add_executable(client_filters_test tests/clientfilters_test.cpp src/client.cpp src/itemmodel.cpp src/itemmodel.h src/validator.cpp)
    add_executable(order_status_test tests/order_status_test.cpp src/client.cpp src/clientexchange.cpp)
    add_executable(client_orders_dialog_test tests/client_orders_dialog_test.cpp src/clientordersdialog.cpp src/client.cpp)
    foreach(target IN ITEMS client_filters_test order_status_test client_orders_dialog_test)
        target_compile_features(${target} PRIVATE cxx_std_17)
        target_include_directories(${target} PRIVATE src)
        target_link_libraries(${target} PRIVATE Qt6::Widgets)
        if(MSVC)
            target_compile_options(${target} PRIVATE /utf-8)
        endif()
        add_test(NAME ${target} COMMAND ${target})
        set_tests_properties(${target} PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 20)
        if(WIN32 AND CMAKE_VERSION VERSION_GREATER_EQUAL 3.22)
            set_tests_properties(${target} PROPERTIES
                ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:$<TARGET_FILE_DIR:Qt6::Core>")
        endif()
    endforeach()
    qt_add_executable(app_icon_test tests/app_icon_test.cpp)
    target_link_libraries(app_icon_test PRIVATE Qt6::Gui)
    qt_add_resources(app_icon_test "app_icon_test" PREFIX "/" FILES assets/MiniCRM.png)
    add_test(NAME app_icon COMMAND app_icon_test)
    set_tests_properties(app_icon PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    if(WIN32)
        add_test(NAME help_chat_windows_profile COMMAND help_chat_test --profile)
        qt_add_executable(admin_settings_test tests/admin_settings_test.cpp src/adminsettings.cpp src/adminsettings.h)
        target_compile_features(admin_settings_test PRIVATE cxx_std_17)
        if(MSVC)
            target_compile_options(admin_settings_test PRIVATE /utf-8)
        endif()
        target_include_directories(admin_settings_test PRIVATE src)
        target_link_libraries(admin_settings_test PRIVATE Qt6::Widgets Qt6::Sql Qt6::Network bcrypt crypt32)
        add_test(NAME admin_settings_gate COMMAND admin_settings_test)
        set_tests_properties(help_chat_windows_profile admin_settings_gate PROPERTIES
            ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 20)
    endif()
    set_tests_properties(clientsegmentation orderforecast chart_explanation help_chat exchange_rates PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    if(WIN32 AND CMAKE_VERSION VERSION_GREATER_EQUAL 3.22)
        set_tests_properties(clientsegmentation orderforecast chart_explanation help_chat exchange_rates
            validator_blank_name validator_missing_contact validator_email_without_phone PROPERTIES
            ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:$<TARGET_FILE_DIR:Qt6::Core>")
    endif()
endif()
