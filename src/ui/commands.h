// Menu and accelerator command ids. tests/app_test.py uses the same numbers.
#pragma once

namespace mdpp::ui {

enum Command : int {
    kNew = 100, kOpen, kSave, kSaveAs, kSaveAll, kClose, kExit, kReload, kImport, kExport, kConvert, kAttachments, kFileTypes, kQuick, kQuickSlash, kLearn, kPrint,
    kUndo = 120, kRedo, kCut, kCopy, kPaste, kSelectAll, kFind, kReplace, kFindNext, kFindPrevious, kGoToLine, kComment, kSettings, kLanguage,
    kFold, kUnfold, kFoldAll, kUnfoldAll, kBookmark, kNextBookmark, kPreviousBookmark, kClearBookmarks,
    kOpenFolder, kSideBar, kFindInFiles, kNextPlace, kPreviousPlace,
    kSpelling, kNextMisspelled, kSpellLanguage,
    kWrap = 150, kWhitespace, kZoomIn, kZoomOut, kZoomReset, kNextTab, kPreviousTab, kToggleView, kGuide,
    kOutline = 160, kCounts, kTableRow, kTableRowDelete, kTableColumn, kTableColumnDelete, kTableLeft, kTableCenter, kTableRight, kTableTidy,
    kReopenUtf8 = 170, kReopenUtf16Le, kReopenUtf16Be, kReopenAnsi,
    kEncodeUtf8 = 180, kEncodeUtf8Bom, kEncodeUtf16Le, kEncodeUtf16Be, kEncodeAnsi,
    kEolCrLf = 190, kEolLf, kEolCr,
    kLineDuplicate = 210, kLineDelete, kLineMoveUp, kLineMoveDown, kLineJoin, kLineSort, kLineTrim, kLineUpper, kLineLower, kLineIndent, kLineOutdent,
    kThemeSystem = 230, kThemeLight, kThemeDark, kResetKeys, kFindAnything, kDeckFocus, kAskFormats, kRunScripts, kSession, kGlass,
    kNewFormat = 240,  // Plus the convert::Format.
    kAiConnect = 260, kAiHelp, kAiAllow, kAiStop, kAiPause, kAiNext, kAiKeepAll, kAiUndoAll, kAiKeepOne, kAiUndoOne, kAiText,
    kReadAs = 280, // Plus the convert::Markup.
    kBeside = 285, kCompare, kNextDifference, kPreviousDifference, kTakeDifference, kOtherPane = 297, kScrollTogether,
    kSuggestion = 290, kSpellAdd = 295, kSpellIgnore,
    kHistory = 200, kKeepHistory, kClearHistory, kDocumentType, kAbout, kCheckUpdates, kAutoUpdate, kTour, kVariant, kWebPictures,
    kFindText = 300, kReplaceText, kFindNextButton, kFindPreviousButton, kReplaceButton, kReplaceAllButton, kMatchCase, kWholeWord,
    kRegex, kFindStatus, kFindClose,
    kHistoryVersions = 320, kHistoryParts, kHistoryThen, kHistoryNow, kHistoryRestorePart, kHistoryRestoreAll,
    kAttachmentList = 330, kAttachmentAdd, kAttachmentSave, kAttachmentRemove,
    kFileTypesMenu = 339, kFileTypesOther, kFileTypesFirst, // Plus the setup::FileKind.
    kSettingsFont = 350, kSettingsSize, kSettingsTab, kSettingsSpaces, kSettingsGuess, kSettingsBrackets, kSettingsLists,
    kLessonLeave = 370, kLessonBack, kLessonHelp, kLessonNext,
    kSideFilesTab = 380, kSideSearchTab, kSideClose, kSideFolder, kSideText, kSideCase, kSideWord, kSideRegex, kSideOnly, kSideStatus, kSideFiles, kSideResults,
    kPaneFirst = 392, // And the other one.
    kSideOutlineTab = 394, kSideOutline,
    kRecentFirst = 400, kRecentLast = 499,
    kLayerFirst = 500, // Plus the layer's number, less one.
    kLayerKey = 600,   // Plus the letter: an Alt+letter command of the active layer.
    kTextKey = 700,    // Plus the letter: the same command of the Text layer.
    kMenuFirst = 800,  // Plus the position: the menu buttons in the title bar.
    kLayerItem = 1000, // Plus the layer times kLayerSize and the position in it.
    kLayerSize = 32,
};

} // namespace mdpp::ui
