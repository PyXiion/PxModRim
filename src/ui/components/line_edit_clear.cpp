#include "ui/components/line_edit_clear.hpp"

#include <QAction>
#include <QLineEdit>

#include "ui/components/icons.hpp"
#include "ui/theme/palette.hpp"

namespace px::modrim {

QAction* addClearAction(QLineEdit* edit) {
  auto* action = edit->addAction(icon(u"close", 16, paletteValue(u"TEXT_DIM")),
                                 QLineEdit::TrailingPosition);
  action->setObjectName(QStringLiteral("clearSearchAction"));
  action->setText(QStringLiteral("Clear"));
  action->setToolTip(QStringLiteral("Clear"));
  const auto syncVisibility = [edit, action] {
    action->setVisible(!edit->text().isEmpty());
  };
  QObject::connect(edit, &QLineEdit::textChanged, action, syncVisibility);
  QObject::connect(action, &QAction::triggered, edit, [edit] {
    edit->clear();
    edit->setFocus(Qt::OtherFocusReason);
  });
  syncVisibility();
  return action;
}

}  // namespace px::modrim
