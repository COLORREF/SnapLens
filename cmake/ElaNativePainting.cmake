# 仅适配静态目标的构建副本。Ela 的控件已有 paintEvent 或 QProxyStyle，
# 其余透明背景、视口边框和文字留白由 Qt 的局部属性表达。
macro(snaplens_ela_native_painting)
    if(_source MATCHES "setStyleSheet")
        if(_file STREQUAL "ElaLineEdit.cpp")
            string(REGEX REPLACE "setStyleSheet\\([^)]*\\);" "setTextMargins(10, 0, 0, 0);" _source "${_source}")
        elseif(_file MATCHES "^Ela(Double)?SpinBox.cpp$")
            string(REGEX REPLACE "setStyleSheet\\([^)]*padding-left[^)]*\\);" "setTextMargins(10, 0, 0, 3);" _source "${_source}")
            string(REGEX REPLACE "setStyleSheet\\([^)]*padding-bottom[^)]*\\);" "setTextMargins(0, 0, 0, 3);" _source "${_source}")
        elseif(_file MATCHES "Ela(BaseListView|RibbonBarView|ScrollArea|ActionCommanderView).cpp$")
            string(REGEX REPLACE "setStyleSheet\\([^)]*transparent[^)]*\\);"
                "setFrameShape(QFrame::NoFrame); viewport()->setAutoFillBackground(false);" _source "${_source}")
        elseif(_file MATCHES "Ela(PlainTextEdit|ListView|TableView|TreeView|NavigationView|PivotView).cpp$")
            string(REGEX REPLACE "setStyleSheet\\([^)]*transparent[^)]*\\);"
                "viewport()->setAutoFillBackground(false);" _source "${_source}")
        elseif(_file STREQUAL "ElaTeachingTip.cpp")
            string(REGEX REPLACE "setStyleSheet\\([^)]*transparent[^)]*\\);"
                "setFrameShape(QFrame::NoFrame); d->_contentScrollArea->viewport()->setAutoFillBackground(false);" _source "${_source}")
        else()
            string(REGEX REPLACE "setStyleSheet\\(\"#[A-Za-z0-9]+[{]background-color:transparent;?[}]\"\\);"
                "setAutoFillBackground(false);" _source "${_source}")
        endif()
        if(_source MATCHES "setStyleSheet")
            message(FATAL_ERROR "Ela ${_file} 中包含未适配的控件样式，请检查 SDK 更新")
        endif()
    endif()
endmacro()
