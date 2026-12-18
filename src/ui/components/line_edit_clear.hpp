#pragma once

class QAction;
class QLineEdit;

namespace px::modrim {

// Adds the trailing clear action to `edit` using the bundled close icon.
// Qt's built-in clear button resolves the style's clear icon per line edit,
// which is expensive for the first field; this action follows the field's text
// (a disabled parent disables the button), clears through QLineEdit::clear()
// and returns focus to the field.
QAction* addClearAction(QLineEdit* edit);

}  // namespace px::modrim
