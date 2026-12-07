cmake_minimum_required(VERSION 3.19)
project(CashControl LANGUAGES CXX)

find_package(Qt6 6.5 REQUIRED COMPONENTS Core Widgets Network)

qt_standard_project_setup()

qt_add_executable(CashControl
    WIN32 MACOSX_BUNDLE
    main.cpp
    mainwindow.cpp
    mainwindow.h
    mainwindow.ui
    transaction.h transaction.cpp
    expense.h expense.cpp
    income.h income.cpp
    transactionmanager.h transactionmanager.cpp
    filemanager.h filemanager.cpp
    addtransactiondialog.h addtransactiondialog.cpp addtransactiondialog.ui
    chartwidgets.h chartwidgets.cpp
    excelexporter.h excelexporter.cpp
    transactionimporter.h transactionimporter.cpp
    theme.h theme.cpp
    cache.h
    finance.h finance.cpp
    recurring.h recurring.cpp
    recurringdialog.h recurringdialog.cpp
    perioddialog.h perioddialog.cpp
    reportgenerator.h reportgenerator.cpp
    nbu.h nbu.cpp
    monobank.h monobank.cpp
    monobankdialog.h monobankdialog.cpp
    globalhotkey.h globalhotkey.cpp

    user.h user.cpp
    authmanager.h authmanager.cpp
    logindialog.h logindialog.cpp logindialog.ui
    registerdialog.h registerdialog.cpp registerdialog.ui


)

qt_add_resources(CashControl "app_icons"
    PREFIX "/"
    FILES
        icons/chevron-down.png
        icons/chevron-down@2x.png
        icons/check.png
        icons/check@2x.png
)

# Потрібно, щоб згенерований ui_mainwindow.h знаходив chartwidgets.h
target_include_directories(CashControl PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})

target_link_libraries(CashControl
    PRIVATE
        Qt::Core
        Qt::Widgets
        Qt::Network
)

if(WIN32)
    target_link_libraries(CashControl PRIVATE user32)
endif()

install(TARGETS CashControl
    BUNDLE  DESTINATION .
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
)

qt_generate_deploy_app_script(
    TARGET CashControl
    OUTPUT_SCRIPT deploy_script
    NO_UNSUPPORTED_PLATFORM_ERROR
)
install(SCRIPT ${deploy_script})
