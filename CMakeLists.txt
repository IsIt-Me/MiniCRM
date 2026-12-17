cmake_minimum_required(VERSION 3.21)
project(MiniCRM VERSION 1.0.0 LANGUAGES CXX)

find_package(Qt6 6.4 REQUIRED COMPONENTS Core Gui Widgets Sql Network Concurrent)
qt_standard_project_setup()
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTOMOC ON)

qt_add_executable(MiniCRM WIN32
    src/main.cpp src/mainwindow.cpp src/mainwindow.h
    src/client.cpp src/client.h src/validator.cpp src/validator.h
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
qt_add_resources(MiniCRM "activity_model" PREFIX "/segmentation" FILES models/order-activity-model.json)
qt_add_resources(MiniCRM "user_help" PREFIX "/help" FILES docs/user-guide.md)
target_compile_features(MiniCRM PRIVATE cxx_std_17)
target_compile_definitions(MiniCRM PRIVATE QT_MESSAGELOGCONTEXT)
target_link_libraries(MiniCRM PRIVATE Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Sql Qt6::Network Qt6::Concurrent)
if(MSVC)
    target_compile_options(MiniCRM PRIVATE /utf-8)
endif()
install(TARGETS MiniCRM RUNTIME DESTINATION bin)


include(CTest)
if(BUILD_TESTING)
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
    set_tests_properties(clientsegmentation orderforecast chart_explanation help_chat exchange_rates PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    if(WIN32 AND CMAKE_VERSION VERSION_GREATER_EQUAL 3.22)
        set_tests_properties(clientsegmentation orderforecast chart_explanation help_chat exchange_rates
            validator_blank_name validator_missing_contact validator_email_without_phone PROPERTIES
            ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:$<TARGET_FILE_DIR:Qt6::Core>")
    endif()
endif()
