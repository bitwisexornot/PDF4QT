// readerwindow.cpp | Pdf4QtApp/readerwindow.cpp | rev 1.10.0
#include "readerwindow.h"
#include "readerfeatures.h"
#include "readerview.h"

#include "pdfdeferreddeletion.h"
#include "pdfdrawspacecontroller.h"
#include "pdfdrawwidget.h"
#include "pdfoutline.h"

#include <QActionGroup>
#include <QDockWidget>
#include <QDropEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QMimeData>
#include <QPushButton>
#include <QSpinBox>
#include <QStackedWidget>
#include <QStatusBar>
#include <QStyle>
#include <QTabBar>
#include <QTabWidget>
#include <QToolBar>
#include <QToolButton>
#include <QTextDocument>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <utility>

namespace pdf
{

ReaderWindow::ReaderWindow(QWidget* parent, ReaderSettings settings) :
    QMainWindow(parent),
    m_defaults(settings),
    m_lastSettings(settings),
    m_stack(new QStackedWidget(this)),
    m_tabs(new QTabWidget(this)),
    m_sidebar(new QDockWidget(tr("Contents"), this)),
    m_outline(new QTreeWidget(m_sidebar)),
    m_bar(new QToolBar(tr("Reader"), this)),
    m_searchBar(new QToolBar(tr("Find"), this)),
    m_query(new QLineEdit(this)),
    m_page(new QSpinBox(this)),
    m_count(new QLabel(this)),
    m_zoom(new QSpinBox(this)),
    m_layout(new QActionGroup(this))
{
    resize(1030, 780);
    setAcceptDrops(true);
    setCentralWidget(m_stack);
    auto* welcome = new QWidget(this);
    auto* box = new QVBoxLayout(welcome);
    auto* logo = new QLabel(welcome);
    logo->setPixmap(windowIcon().pixmap(72));
    auto* heading = new QLabel(tr("PDF4QT Reader"), welcome);
    QFont title = heading->font();
    title.setPointSize(18);
    title.setBold(true);
    heading->setFont(title);
    auto* open = new QPushButton(tr("Open PDF…"), welcome);
    open->setMinimumSize(152, 36);
    box->setSpacing(16);
    box->addStretch();
    box->addWidget(logo, 0, Qt::AlignCenter);
    box->addWidget(heading, 0, Qt::AlignCenter);
    box->addWidget(open, 0, Qt::AlignCenter);
    box->addWidget(new QLabel(tr("Or drop PDF files here"), welcome), 0, Qt::AlignCenter);
    box->addStretch();
    connect(open, &QPushButton::clicked, this, &ReaderWindow::chooseFiles);
    m_stack->addWidget(welcome);
    m_stack->addWidget(m_tabs);
    m_tabs->setTabsClosable(true);
    m_tabs->setMovable(true);
    m_tabs->setDocumentMode(true);
    m_tabs->setElideMode(Qt::ElideMiddle);
    connect(m_tabs, &QTabWidget::currentChanged, this, &ReaderWindow::activateTab);
    connect(m_tabs, &QTabWidget::tabCloseRequested, this, &ReaderWindow::closeTab);

    auto* file = menuBar()->addMenu(tr("&File"));
    auto* edit = menuBar()->addMenu(tr("&Edit"));
    auto* display = menuBar()->addMenu(tr("&View"));
    addToolBar(m_bar);
    m_bar->setMovable(false);
    m_bar->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_bar->setIconSize(QSize(16, 16));
    m_bar->addAction(file->addAction(style()->standardIcon(QStyle::SP_DialogOpenButton),
                                  tr("&Open…"), QKeySequence::Open, this, &ReaderWindow::chooseFiles));

    const auto action = [this](QMenu* menu, const QString& label, const QKeySequence& key, auto callback)
    {
        auto* item = menu->addAction(label, key, this, [this, callback]()
        {
            if (view())
                callback();
        });
        addAction(item);
        m_documentActions.append(item);
        return item;
    };
    m_bar->addAction(action(file, tr("&Print…"), QKeySequence::Print, [this]() { view()->features()->print(); }));
    auto* closeTabAction = action(file, tr("&Close tab"), {}, [this]() { closeTab(m_tabs->currentIndex()); });
    closeTabAction->setShortcuts({ QKeySequence(Qt::CTRL | Qt::Key_W), QKeySequence(Qt::CTRL | Qt::Key_F4) });
    file->addSeparator();
    file->addAction(tr("E&xit"), QKeySequence(Qt::CTRL | Qt::Key_Q), this, &QWidget::close);

    m_select = action(edit, tr("Select text"), QKeySequence(Qt::CTRL | Qt::Key_T),
                      [this]() { view()->setSelectText(m_select->isChecked()); });
    m_select->setCheckable(true);
    action(edit, tr("&Copy"), QKeySequence::Copy, [this]()
    {
        if (auto* field = qobject_cast<QLineEdit*>(focusWidget()))
            field->copy();
        else
            view()->copySelection();
    });
    auto* find = action(edit, tr("&Find…"), QKeySequence::Find, [this]()
    {
        m_searchBar->show();
        m_query->setFocus();
        m_query->selectAll();
    });
    auto* next = action(edit, tr("Find next"), QKeySequence(Qt::Key_F3), [this]() { search(false); });
    auto* previous = action(edit, tr("Find previous"), QKeySequence(Qt::SHIFT | Qt::Key_F3), [this]() { search(true); });

    m_bar->addSeparator();
    const auto operation = [this, display, action](const QString& text, const QKeySequence& key, PDFDrawWidgetProxy::Operation op)
    {
        return action(display, text, key, [this, op]() { proxy()->performOperation(op); });
    };
    auto* back = operation(tr("Previous page"), QKeySequence(Qt::ALT | Qt::Key_Left), PDFDrawWidgetProxy::NavigatePreviousPage);
    auto* forward = operation(tr("Next page"), QKeySequence(Qt::ALT | Qt::Key_Right), PDFDrawWidgetProxy::NavigateNextPage);
    const auto arrow = [this](QAction* item, QStyle::StandardPixmap icon)
    {
        item->setIcon(style()->standardIcon(icon));
        m_bar->addAction(item);
        if (auto* button = qobject_cast<QToolButton*>(m_bar->widgetForAction(item)))
            button->setToolButtonStyle(Qt::ToolButtonIconOnly);
    };
    arrow(back, QStyle::SP_ArrowUp);
    m_page->setObjectName(QStringLiteral("pageNumber"));
    m_page->setAccessibleName(tr("Page"));
    m_page->setKeyboardTracking(false);
    m_page->setButtonSymbols(QAbstractSpinBox::NoButtons);
    m_page->setAlignment(Qt::AlignCenter);
    m_page->setMinimumWidth(56);
    m_bar->addWidget(m_page);
    m_bar->addWidget(m_count);
    arrow(forward, QStyle::SP_ArrowDown);
    connect(m_page, &QSpinBox::valueChanged, this, [this](int page)
    {
        if (view())
            proxy()->goToPage(page - 1);
    });
    action(display, tr("Go to page…"), QKeySequence(Qt::CTRL | Qt::Key_G), [this]()
    {
        m_page->setFocus();
        m_page->selectAll();
    });

    m_bar->addSeparator();
    display->addSeparator();
    auto* out = operation(tr("Zoom out"), QKeySequence::ZoomOut, PDFDrawWidgetProxy::ZoomOut);
    auto* in = operation(tr("Zoom in"), QKeySequence::ZoomIn, PDFDrawWidgetProxy::ZoomIn);
    out->setIconText(QStringLiteral("−"));
    in->setIconText(QStringLiteral("+"));
    m_bar->addAction(out);
    m_zoom->setObjectName(QStringLiteral("zoomPercent"));
    m_zoom->setAccessibleName(tr("Zoom"));
    m_zoom->setRange(qRound(PDFDrawWidgetProxy::getMinZoom() * 100), qRound(PDFDrawWidgetProxy::getMaxZoom() * 100));
    m_zoom->setKeyboardTracking(false);
    m_zoom->setButtonSymbols(QAbstractSpinBox::NoButtons);
    m_zoom->setAlignment(Qt::AlignCenter);
    m_zoom->setSuffix(QStringLiteral("%"));
    m_bar->addWidget(m_zoom);
    m_bar->addAction(in);
    connect(m_zoom, &QSpinBox::valueChanged, this, [this](int percent)
    {
        if (view())
            proxy()->zoom(percent / 100.0);
    });
    action(display, tr("Actual size"), QKeySequence(Qt::CTRL | Qt::Key_1), [this]() { proxy()->zoom(1.0); });
    auto* fitPage = operation(tr("Fit page"), QKeySequence(Qt::CTRL | Qt::Key_0), PDFDrawWidgetProxy::ZoomFit);
    auto* fitWidth = operation(tr("Fit width"), QKeySequence(Qt::CTRL | Qt::Key_2), PDFDrawWidgetProxy::ZoomFitWidth);
    auto* fitHeight = operation(tr("Fit height"), QKeySequence(Qt::CTRL | Qt::Key_3), PDFDrawWidgetProxy::ZoomFitHeight);
    fitPage->setObjectName(QStringLiteral("fitPage"));
    fitWidth->setObjectName(QStringLiteral("fitWidth"));
    fitHeight->setObjectName(QStringLiteral("fitHeight"));
    m_bar->addAction(fitPage);
    m_bar->addAction(fitWidth);
    operation(tr("Rotate right"), QKeySequence(Qt::CTRL | Qt::Key_R), PDFDrawWidgetProxy::RotateRight);
    operation(tr("Rotate left"), QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_R), PDFDrawWidgetProxy::RotateLeft);
    m_bar->addSeparator();
    m_bar->addAction(m_select);
    m_bar->addAction(find);

    display->addSeparator();
    const auto layout = [this, action, display](const QString& name, PageLayout mode)
    {
        auto* item = action(display, name, {}, [this, mode]()
        {
            const bool right = mode == PageLayout::TwoColumnLeft && view()->firstPageOnRightSide();
            proxy()->setPageLayout(right ? PageLayout::TwoColumnRight : mode);
        });
        item->setCheckable(true);
        item->setData(int(mode));
        m_layout->addAction(item);
        return item;
    };
    layout(tr("Single page"), PageLayout::SinglePage);
    layout(tr("Continuous"), PageLayout::OneColumn);
    layout(tr("Facing pages"), PageLayout::TwoColumnLeft)->setObjectName(QStringLiteral("facingPages"));
    m_firstPageOnRightSide = action(display, tr("First page on right side"), {}, [this]()
    {
        const bool right = m_firstPageOnRightSide->isChecked();
        view()->setFirstPageOnRightSide(right);
        proxy()->setPageLayout(right ? PageLayout::TwoColumnRight : PageLayout::TwoColumnLeft);
    });
    m_firstPageOnRightSide->setObjectName(QStringLiteral("firstPageOnRightSide"));
    m_firstPageOnRightSide->setCheckable(true);

    m_autoCropPages = action(display, tr("Auto-crop Pages"), {}, [this]()
    {
        view()->setAutoCropPages(m_autoCropPages->isChecked());
    });
    m_autoCropPages->setObjectName(QStringLiteral("autoCropPages"));
    m_autoCropPages->setCheckable(true);
    addFiltersMenu(display);
    display->addSeparator();
    m_outline->setHeaderHidden(true);
    m_outline->setUniformRowHeights(true);
    m_sidebar->setWidget(m_outline);
    m_sidebar->setAllowedAreas(Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea);
    addDockWidget(Qt::LeftDockWidgetArea, m_sidebar);
    m_sidebar->hide();
    auto* contents = m_sidebar->toggleViewAction();
    contents->setShortcut(QKeySequence(Qt::Key_F12));
    display->addAction(contents);
    connect(m_outline, &QTreeWidget::itemExpanded, this, &ReaderWindow::populateOutline);
    connect(m_outline, &QTreeWidget::currentItemChanged, this, [this](QTreeWidgetItem* item)
    {
        if (!item)
            return;
        if (const auto* entry = outlineItem(item))
            view()->followLink(entry->getAction());
    });
    m_maximize = display->addAction(tr("Maximize window"), this, [this]()
    {
        if (m_maximize->isChecked())
            showMaximized();
        else
            showNormal();
    });
    m_maximize->setObjectName(QStringLiteral("maximizeWindow"));
    m_maximize->setCheckable(true);

    m_fullScreen = display->addAction(tr("Full screen"), QKeySequence(Qt::Key_F11), this, [this]()
    {
        const bool enter = !isFullScreen();
        menuBar()->setVisible(!enter);
        m_bar->setVisible(!enter && view());
        m_tabs->tabBar()->setVisible(!enter);
        statusBar()->setVisible(!enter || m_searchBar->isVisible());
        setWindowState(windowState() ^ Qt::WindowFullScreen);
    });
    addAction(m_fullScreen);

    addToolBarBreak();
    addToolBar(m_searchBar);
    m_searchBar->setMovable(false);
    connect(m_searchBar, &QToolBar::visibilityChanged, this, [this](bool visible)
    {
        statusBar()->setVisible(visible || !isFullScreen());
    });
    m_query->setObjectName(QStringLiteral("findText"));
    m_query->setPlaceholderText(tr("Find in document"));
    m_query->setClearButtonEnabled(true);
    m_query->setAccessibleName(tr("Find in document"));
    connect(m_query, &QLineEdit::returnPressed, this, [this]() { search(false); });
    connect(m_query, &QLineEdit::textChanged, this, [this]()
    {
        if (view())
            view()->features()->find({});
    });
    m_searchBar->addWidget(m_query);
    m_searchBar->addAction(previous);
    m_searchBar->addAction(next);
    m_searchBar->addAction(tr("Close"), this, &ReaderWindow::hideSearch);
    m_searchBar->hide();
    activateTab();
}

void ReaderWindow::changeEvent(QEvent* event)
{
    QMainWindow::changeEvent(event);
    if (m_maximize && event->type() == QEvent::WindowStateChange)
    {
        m_maximize->setChecked(isMaximized());
        m_maximize->setEnabled(!isFullScreen());
    }
}

void ReaderWindow::addFiltersMenu(QMenu* display)
{
    auto* menu = display->addMenu(tr("Filters"));
    menu->setObjectName(QStringLiteral("imageFilters"));
    m_documentActions.append(menu->menuAction());
    m_filters = new QActionGroup(menu);
    m_strengths = new QActionGroup(menu);
    using Type = PDFImageFilter::Type;
    using Strength = PDFImageFilter::Strength;

    const auto addFilter = [this, menu](const QString& name, Type type)
    {
        auto* item = menu->addAction(name);
        item->setCheckable(true);
        item->setData(int(type));
        m_filters->addAction(item);
    };
    addFilter(tr("None"), Type::None);
    menu->addSeparator();
    addFilter(tr("Box"), Type::Box);
    addFilter(tr("Fast guided"), Type::FastGuided);
    addFilter(tr("Fast bilateral"), Type::FastBilateral);
    addFilter(tr("Permutohedral bilateral"), Type::PermutohedralBilateral);
    addFilter(tr("Propagated"), Type::Propagated);
    addFilter(tr("Contrast adaptive sharpening"), Type::ContrastAdaptiveSharpening);
    addFilter(tr("Domain transform sharpening"), Type::DomainTransformSharpening);
    menu->addSeparator();
    m_strengthMenu = menu->addMenu(tr("Strength"));
    const auto addStrength = [this](const QString& name, Strength strength)
    {
        auto* item = m_strengthMenu->addAction(name);
        item->setCheckable(true);
        item->setData(int(strength));
        m_strengths->addAction(item);
    };
    addStrength(tr("Low"), Strength::Low);
    addStrength(tr("Medium"), Strength::Medium);
    addStrength(tr("High"), Strength::High);

    const auto activate = [this]()
    {
        if (view())
        {
            proxy()->setImageFilter({ Type(m_filters->checkedAction()->data().toInt()),
                                      Strength(m_strengths->checkedAction()->data().toInt()) });
            refresh();
        }
    };
    connect(m_filters, &QActionGroup::triggered, this, activate);
    connect(m_strengths, &QActionGroup::triggered, this, activate);
}

void ReaderWindow::applyDefaults(ReaderView* tab)
{
    auto* canvas = tab->widget()->getDrawWidgetProxy();
    tab->setFirstPageOnRightSide(m_defaults.right);
    switch (m_defaults.layout)
    {
        case ReaderSettings::Layout::Single: canvas->setPageLayout(PageLayout::SinglePage); break;
        case ReaderSettings::Layout::Continuous: canvas->setPageLayout(PageLayout::OneColumn); break;
        case ReaderSettings::Layout::Facing:
            canvas->setPageLayout(m_defaults.right ? PageLayout::TwoColumnRight : PageLayout::TwoColumnLeft);
            break;
    }
    for (int turns = (m_defaults.rotationDegrees / 90) % 4; turns > 0; --turns)
        canvas->performOperation(PDFDrawWidgetProxy::RotateRight);
    canvas->setImageFilter(m_defaults.filter);
    tab->setAutoCropPages(m_defaults.autoCrop);
    tab->setSelectText(m_defaults.selectText);
    switch (m_defaults.zoom)
    {
        case ReaderSettings::Zoom::Width: canvas->performOperation(PDFDrawWidgetProxy::ZoomFitWidth); break;
        case ReaderSettings::Zoom::Height: canvas->performOperation(PDFDrawWidgetProxy::ZoomFitHeight); break;
        case ReaderSettings::Zoom::Page: canvas->performOperation(PDFDrawWidgetProxy::ZoomFit); break;
        case ReaderSettings::Zoom::Percent: canvas->zoom(m_defaults.zoomPercent / 100.0); break;
    }
    canvas->goToPage(0);
    refresh();
}

ReaderSettings ReaderWindow::settings() const
{
    ReaderSettings result = m_lastSettings;
    result.maximized = isMaximized();
    result.showContents = contentsRequested();
    if (auto* tab = view())
    {
        result.fullScreen = isFullScreen();
        result.rotationDegrees = 90 * int(proxy()->getPageRotation());
        result.right = tab->firstPageOnRightSide();
        result.autoCrop = tab->isAutoCropPages();
        result.selectText = tab->isSelectingText();
        result.filter = proxy()->getImageFilter();
        const auto mode = proxy()->getPageLayout();
        result.layout = mode == PageLayout::SinglePage ? ReaderSettings::Layout::Single :
                        mode == PageLayout::OneColumn ? ReaderSettings::Layout::Continuous : ReaderSettings::Layout::Facing;
        const auto hint = proxy()->getZoomFitHint();
        if (hint)
        {
            using Hint = PDFDrawWidgetProxy::ZoomHint;
            result.zoom = *hint == Hint::FitWidth ? ReaderSettings::Zoom::Width :
                          *hint == Hint::FitHeight ? ReaderSettings::Zoom::Height : ReaderSettings::Zoom::Page;
        }
        else
        {
            result.zoom = ReaderSettings::Zoom::Percent;
            result.zoomPercent = qRound(proxy()->getZoom() * 100);
        }
    }
    return result;
}

ReaderWindow::~ReaderWindow()
{
    while (m_tabs->count())
        closeTab(m_tabs->count() - 1);
}

ReaderView* ReaderWindow::view() const
{
    return qobject_cast<ReaderView*>(m_tabs->currentWidget());
}

PDFDrawWidgetProxy* ReaderWindow::proxy() const
{
    return view()->widget()->getDrawWidgetProxy();
}

void ReaderWindow::chooseFiles()
{
    const auto paths = QFileDialog::getOpenFileNames(this, tr("Open PDF"), {}, tr("PDF documents (*.pdf);;All files (*)"));
    for (const auto& path : paths)
        openFile(path);
}

void ReaderWindow::openFile(const QString& fileName)
{
    const QFileInfo file(fileName);
    for (int i = 0; i < m_tabs->count(); ++i)
    {
        if (QFileInfo(static_cast<ReaderView*>(m_tabs->widget(i))->fileName()) == file)
        {
            m_tabs->setCurrentIndex(i);
            return;
        }
    }

    auto* tab = new ReaderView(m_tabs);
    tab->resize(m_tabs->isVisible() ? m_tabs->size() : m_stack->size());
    QString error;
    if (!tab->load(file.absoluteFilePath(), &error))
    {
        delete tab;
        if (!error.isEmpty())
        {
            QMessageBox warning(QMessageBox::Warning, tr("Open PDF"), {}, QMessageBox::Ok, this);
            warning.setTextFormat(Qt::PlainText);
            warning.setText(tr("Could not open %1.\n%2").arg(file.fileName(), error));
            warning.exec();
        }
        return;
    }
    const auto report = [this, tab](const QString& message)
    {
        if (tab == view())
            statusBar()->showMessage(message);
    };
    connect(tab, &ReaderView::message, this, report);
    connect(tab, &ReaderView::viewChanged, this, [this, tab]()
    {
        if (tab == view())
            refresh();
    });
    const int index = m_tabs->addTab(tab, file.fileName().replace('&', QStringLiteral("&&")));
    m_tabs->setTabToolTip(index, Qt::convertFromPlainText(file.absoluteFilePath()));
    m_tabs->setCurrentIndex(index);
    if (m_tabs->count() == 1 && m_lastSettings.fullScreen && !isFullScreen())
        m_fullScreen->trigger();
    applyDefaults(tab);
}

void ReaderWindow::closeTab(int index)
{
    auto* tab = qobject_cast<ReaderView*>(m_tabs->widget(index));
    if (!tab)
        return;
    if (m_tabs->count() == 1)
        m_lastSettings = settings();
    tab->features()->setDocument({});
    m_tabs->removeTab(index);
    PDFDeferredDeletion::retire(tab);
}

bool ReaderWindow::contentsRequested() const
{
    // A document without an outline temporarily hides the pane.
    return m_outline->topLevelItemCount() ? !m_sidebar->isHidden() : m_lastSettings.showContents;
}

void ReaderWindow::activateTab()
{
    auto* tab = view();
    m_stack->setCurrentIndex(tab ? 1 : 0);
    for (auto* item : std::as_const(m_documentActions))
        item->setEnabled(tab);
    m_bar->setVisible(tab && !isFullScreen());
    m_page->setEnabled(tab);
    m_zoom->setEnabled(tab);
    m_lastSettings.showContents = contentsRequested();
    m_outline->clear();
    if (tab)
    {
        tab->features()->find({});
        tab->widget()->getDrawWidget()->getWidget()->setFocus();
        populateOutline(nullptr);
    }
    else
    {
        m_searchBar->hide();
        if (isFullScreen())
            m_fullScreen->trigger();
    }
    m_fullScreen->setEnabled(tab);
    const bool hasContents = m_outline->topLevelItemCount() > 0;
    m_sidebar->toggleViewAction()->setEnabled(hasContents);
    m_sidebar->setVisible(hasContents && m_lastSettings.showContents);
    setWindowTitle(tab ? tr("%1 — PDF4QT Reader").arg(QFileInfo(tab->fileName()).fileName()) : tr("PDF4QT Reader"));
    statusBar()->clearMessage();
    refresh();
}

void ReaderWindow::refresh()
{
    const QSignalBlocker pageBlocker(m_page);
    const QSignalBlocker zoomBlocker(m_zoom);
    auto* tab = view();
    m_select->setChecked(tab && tab->isSelectingText());
    const int pages = tab ? tab->pageCount() : 0;
    m_page->setRange(pages ? 1 : 0, pages);
    m_page->setValue(tab ? tab->currentPage() + 1 : 0);
    m_count->setText(tr(" / %1 ").arg(pages));
    m_zoom->setValue(tab ? qRound(proxy()->getZoom() * 100) : 100);
    // Both first-page positions share the same exclusive Facing pages action.
    const auto layout = tab ? proxy()->getPageLayout() : PageLayout::OneColumn;
    const auto mode = layout == PageLayout::TwoColumnRight ? PageLayout::TwoColumnLeft : layout;
    for (auto* item : m_layout->actions())
        item->setChecked(tab && item->data().toInt() == int(mode));
    m_firstPageOnRightSide->setEnabled(tab && mode == PageLayout::TwoColumnLeft);
    m_firstPageOnRightSide->setChecked(tab && tab->firstPageOnRightSide());
    m_autoCropPages->setChecked(tab && tab->isAutoCropPages());
    const auto filter = tab ? proxy()->getImageFilter() : m_defaults.filter;
    for (auto* item : m_filters->actions())
        item->setChecked(item->data().toInt() == int(filter.type));
    for (auto* item : m_strengths->actions())
        item->setChecked(item->data().toInt() == int(filter.strength));
    m_strengthMenu->setEnabled(tab && filter.type != PDFImageFilter::Type::None);
}

void ReaderWindow::search(bool backward)
{
    if (!view())
        return;
    m_searchBar->show();
    if (m_query->text().isEmpty())
        m_query->setFocus();
    else
        view()->features()->find(m_query->text(), backward);
}

void ReaderWindow::hideSearch()
{
    m_searchBar->hide();
    if (view())
    {
        view()->features()->find({});
        view()->widget()->getDrawWidget()->getWidget()->setFocus();
    }
}

// Follow the index path in the current document. Tree items never hold PDF pointers.
const PDFOutlineItem* ReaderWindow::outlineItem(QTreeWidgetItem* item) const
{
    if (!view())
        return nullptr;
    QList<int> path;
    for (; item; item = item->parent())
        path.prepend(item->parent() ? item->parent()->indexOfChild(item) : m_outline->indexOfTopLevelItem(item));
    const auto* entry = view()->document()->getCatalog()->getOutlineRootPtr().data();
    for (int row : std::as_const(path))
    {
        if (!entry || size_t(row) >= entry->getChildCount())
            return nullptr;
        entry = entry->getChild(size_t(row));
    }
    return entry;
}

void ReaderWindow::populateOutline(QTreeWidgetItem* parent)
{
    if (parent && parent->childCount())
        return;
    const auto* entry = outlineItem(parent);
    if (!entry)
        return;
    for (size_t i = 0; i < entry->getChildCount(); ++i)
    {
        const auto* child = entry->getChild(i);
        auto* row = new QTreeWidgetItem(parent ? parent : m_outline->invisibleRootItem());
        row->setText(0, child->getTitle());
        if (child->getChildCount())
            row->setChildIndicatorPolicy(QTreeWidgetItem::ShowIndicator);
    }
}

void ReaderWindow::dragEnterEvent(QDragEnterEvent* event)
{
    for (const auto& url : event->mimeData()->urls())
        if (url.isLocalFile() && url.toLocalFile().endsWith(QStringLiteral(".pdf"), Qt::CaseInsensitive))
        {
            event->acceptProposedAction();
            return;
        }
}

void ReaderWindow::dropEvent(QDropEvent* event)
{
    const auto urls = event->mimeData()->urls();
    event->acceptProposedAction();
    for (const auto& url : urls)
        if (url.isLocalFile() && url.toLocalFile().endsWith(QStringLiteral(".pdf"), Qt::CaseInsensitive))
            openFile(url.toLocalFile());
}

void ReaderWindow::keyPressEvent(QKeyEvent* event)
{
    if (event->key() == Qt::Key_Escape)
    {
        if (m_searchBar->isVisible())
            hideSearch();
        else if (isFullScreen())
            m_fullScreen->trigger();
        else if (view())
            view()->widget()->getDrawWidget()->getWidget()->setFocus();
        return;
    }
    QMainWindow::keyPressEvent(event);
}

} // namespace pdf
