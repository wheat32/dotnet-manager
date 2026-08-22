#pragma once

#include <QLabel>

// A word-wrapped QLabel reports its sizeHint for the unwrapped single-line
// width, so a dialog laid out around one comes out too short for the text it
// actually draws. Giving the label the height its wrapped text needs makes the
// dialog's own sizeHint correct, which is better than pinning the dialog to a
// hand-tuned minimum height that goes stale the moment the text changes.
inline void fitWrappedLabel(QLabel* label, const int availableWidth)
{
    if (label == nullptr || availableWidth <= 0)
    {
        return;
    }
    label->setMinimumHeight(label->heightForWidth(availableWidth));
}
