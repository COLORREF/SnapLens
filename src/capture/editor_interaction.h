#pragma once

#include <QObject>

class QKeyEvent;
class SnipToolbar;

namespace Capture {

class EditBar;
class Editor;
enum class Command;

// 工具栏和键盘通过同一条路径修改编辑器。文字焦点与画布刷新由覆盖层处理。
class EditorInteraction final : public QObject
{
    Q_OBJECT
public:
    EditorInteraction(Editor& editor, SnipToolbar& toolbar);
    bool handleKey(QKeyEvent* event);

signals:
    void finishTextRequested();
    void changed();
    void previewChanged();

private:
    void finishInput();
    void changeTool();
    void execute(Command command);

    Editor& m_editor;
    SnipToolbar& m_toolbar;
    EditBar& m_tools;
};

} // namespace Capture
