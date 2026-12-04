/*
# PostgreSQL Database Modeler (pgModeler)
#
# (c) Copyright 2006-2026 - Raphael Araújo e Silva <raphael@pgmodeler.io>
#
# DEVELOPMENT, MAINTENANCE AND COMMERCIAL DISTRIBUTION BY:
# Nullptr Labs Software e Tecnologia LTDA <contact@nullptrlabs.io>
#
# This program is free software: you can redistribute it and/or modify
# it under the terms of the GNU General Public License as published by
# the Free Software Foundation version 3.
#
# This program is distributed in the hope that it will be useful,
# but WITHOUT ANY WARRANTY; without even the implied warranty of
# MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
# GNU General Public License for more details.
#
# The complete text of GPLv3 is at LICENSE file on source code root directory.
# Also, you can get the complete GNU General Public License at <http://www.gnu.org/licenses/>
*/

#include "mainwindow.h"
#include "utilsns.h"
#include "guiutilsns.h"
#include "tools/bugreportform.h"
#include "tools/modelfixwidget.h"
#include "tools/modelexportwidget.h"
#include <QMimeData>
#include <QDesktopServices>
#include <QButtonGroup>

int MainWindow::ToolsActionsCount {0};
bool MainWindow::confirm_validation {true};
QMap<MainWindow::MWViewsId, QAction *> MainWindow::view_actions {};

const QString MainWindow::TmplWindowTitle { PGM_TR2("Global", "pgModeler %1 - PostgreSQL Database Modeler %2") };

MainWindow::MainWindow(QWidget *parent, Qt::WindowFlags flags) : QMainWindow(parent, flags)
{
	about_wgt = nullptr;
	donate_wgt = nullptr;
	scene_info_wgt = nullptr;
	layers_cfg_wgt = nullptr;
	changelog_wgt = nullptr;
	welcome_wgt = nullptr;
	overview_wgt = nullptr;
	model_nav_wgt = nullptr;
	model_valid_wgt = nullptr;
	configuration_wgt = nullptr;
	model_export_wgt = nullptr;
	fix_tools_wgt = nullptr;
	oper_list_wgt = nullptr;
	model_objs_wgt = nullptr;
	restoration_form = nullptr;
	obj_finder_wgt = nullptr;
	update_notifier_wgt = nullptr;
	current_model = nullptr;
	action_expand_canvas = nullptr;

	setupUi(this);
	pending_op = NoPendingOp;
	curr_view = WelcomeView;
}

void MainWindow::initMainWindow()
{
	window_title = UtilsNs::pgmTr(TmplWindowTitle).arg("Community", GlobalAttributes::PgModelerVersion);
	recent_models_menu = new QMenu(this);
	recent_models_menu->setObjectName("recent_models_menu");

	connect(recent_models_menu, &QMenu::aboutToShow, this, &MainWindow::validateRecentModelsActions);

	QAction *act = clear_recent_menu.menuAction();
	act->setIcon(GuiUtilsNs::getIcon("delete"));
	act->setText(tr("Clear menu"));

	clear_recent_menu.addAction(tr("Missing files only"), this, [this](){
		clearRecentModelsMenu(true);
	});

	clear_recent_menu.addAction(tr("All files"), this, [this]{
		clearRecentModelsMenu(false);
	});

	setWindowTitle(window_title);
	createMainWidgets();
	loadConfigurations();
	configureMenusActionsWidgets();
	connectSignalsToSlots();
	showRightWidgetsBar();
	showBottomWidgetsBar();
	updateRecentModelsMenu();
	configureSamplesMenu();
	applyConfigurations();

	GeneralConfigWidget *conf_wgt = configuration_wgt->getConfigurationWidget<GeneralConfigWidget>();
	std::map<QString, attribs_map >confs = conf_wgt->getConfigurationParams();

	//Restoring the canvas grid options
	action_show_grid->setChecked(confs[Attributes::Configuration][Attributes::ShowCanvasGrid]==Attributes::True);
	action_align_grid->setChecked(confs[Attributes::Configuration][Attributes::AlignObjsToGrid]==Attributes::True);
	action_show_delimiters->setChecked(confs[Attributes::Configuration][Attributes::ShowPageDelimiters]==Attributes::True);
	action_lock_delim->setChecked(confs[Attributes::Configuration][Attributes::LockPageDelimResize]==Attributes::True);
	action_compact_view->setChecked(confs[Attributes::Configuration][Attributes::CompactView]==Attributes::True);

	ObjectsScene::setShowGrid(action_show_grid->isChecked());
	ObjectsScene::setShowPageDelimiters(action_show_delimiters->isChecked());
	ObjectsScene::setAlignObjectsToGrid(action_align_grid->isChecked());

	#ifndef Q_OS_MACOS
		//Hiding/showing the main menu bar depending on the retrieved conf
		bool show_main_menu = confs[Attributes::Configuration][Attributes::ShowMainMenu]==Attributes::True;
		main_menu_mb->setVisible(show_main_menu);

		if(show_main_menu)
			file_menu->addAction(action_hide_main_menu);

		main_menu.menuAction()->setVisible(!show_main_menu);
	#endif

	restoreDockWidgetsSettings();

	//Positioning the update notifier widget before showing it (if there is an update)
	setFloatingWidgetPos(update_notifier_wgt, action_update_found, model_acts_tb, false);
	action_update_found->setVisible(false);

	//If there's no previuos geometry registered for the mainwindow display it maximized
	if(!GeneralConfigWidget::restoreWidgetGeometry(this))
		this->setWindowState(Qt::WindowMaximized);

	// Post initilize plug-ins and installs their widget in main window (if needed)
	PluginsConfigWidget *plugins_conf_wgt = configuration_wgt->getConfigurationWidget<PluginsConfigWidget>();
	plugins_conf_wgt->postInitPlugins();
	installPluginWidgets();

	// Updating drop shadows settings to match the current UI theme
	GuiUtilsNs::updateDropShadows(qApp->allWidgets());
}

MainWindow::~MainWindow()
{
	//This fix the crash on exit at Mac OSX system (but not sure why) (???)
	file_menu->clear();

	delete restoration_form;
	delete overview_wgt;
}

bool MainWindow::mimeDataHasModelFiles(const QMimeData *mime_data)
{
	if(!mime_data || !mime_data->hasUrls())
		return false;

	for(auto &url : mime_data->urls())
	{
		if(!url.toLocalFile().endsWith(GlobalAttributes::DbModelExt, Qt::CaseInsensitive))
			return false;
	}

	return true;
}

void MainWindow::dragEnterEvent(QDragEnterEvent *event)
{
	if(!mimeDataHasModelFiles(event->mimeData()))
	{
		event->ignore();
		return;
	}

	event->accept();
}

void MainWindow::loadModelsFromMimeData(const QMimeData *mime_data)
{
	if(!mimeDataHasModelFiles(mime_data))
		return;

	QStringList dbm_files;
	QString file;

	for(auto &url : mime_data->urls())
	{
		file = url.toLocalFile();

		if(file.endsWith(GlobalAttributes::DbModelExt, Qt::CaseInsensitive))
			dbm_files.append(file);
	}

	loadModels(dbm_files);
}

void MainWindow::addNewLayer(const QString &layer_name)
{
	layers_cfg_wgt->addLayer(layer_name, false);
	current_model->layers_wgt->setAttributes(current_model);
}

void MainWindow::updateModelSelectors()
{
	QList<ModelWidget *> models = model_nav_wgt->getModelWidgets();
	model_export_wgt->updateModels(models);
	fix_tools_wgt->updateModels(models);
}

void MainWindow::dropEvent(QDropEvent *event)
{
	loadModelsFromMimeData(event->mimeData());
}

void MainWindow::configureMenusActionsWidgets()
{
	QAction *act_more = more_actions_menu.menuAction();
	act_more->setObjectName("action_more");
	act_more->setText(tr("More"));
	act_more->setIcon(GuiUtilsNs::getIcon("moreactions"));
	act_more->setToolTip(tr("Additional actions over the model"));

	QToolButton *tool_btn = nullptr;

	QAction *act_arrange_objs = canvas_menu->insertMenu(action_compact_view, &arrange_menu);
	act_arrange_objs->setText(tr("Arrange objects"));
	act_arrange_objs->setToolTip(tr("Rearrange objects over the canvas"));
	act_arrange_objs->setIcon(GuiUtilsNs::getIcon("arrangetables"));
	act_arrange_objs->setEnabled(false);
	model_acts_tb->insertAction(action_compact_view, act_arrange_objs);
	tool_btn = qobject_cast<QToolButton *>(model_acts_tb->widgetForAction(act_arrange_objs));
	tool_btn->setPopupMode(QToolButton::InstantPopup);

	expand_canvas_menu.addAction(tr("Expand to top"), QKeySequence("Ctrl+Shift+Up"),
															 this, &MainWindow::expandSceneRect)->setData(ObjectsScene::ExpandTop);

	expand_canvas_menu.addAction(tr("Expand to left"), QKeySequence("Ctrl+Shift+Left"),
															this, &MainWindow::expandSceneRect)->setData(ObjectsScene::ExpandLeft);

	expand_canvas_menu.addAction(tr("Expand to bottom"), QKeySequence("Ctrl+Shift+Down"),
															this, &MainWindow::expandSceneRect)->setData(ObjectsScene::ExpandBottom);

	expand_canvas_menu.addAction(tr("Expand to right"), QKeySequence("Ctrl+Shift+Right"),
															this, &MainWindow::expandSceneRect)->setData(ObjectsScene::ExpandRight);

	expand_canvas_menu.addSeparator();
	expand_canvas_menu.addAction(tr("Reset geometry"), QKeySequence("Ctrl+Shift+="),
																this, &MainWindow::expandSceneRect)->setData(-1);

	action_expand_canvas = expand_canvas_menu.menuAction();
	canvas_menu->addAction(action_expand_canvas);

	action_expand_canvas->setEnabled(false);
	action_expand_canvas->setText(tr("Expand canvas"));
	action_expand_canvas->setToolTip(tr("Expand the canvas geometry to a specific direction"));
	action_expand_canvas->setIcon(GuiUtilsNs::getIcon("expandcanvas"));
	model_acts_tb->insertAction(act_arrange_objs, action_expand_canvas);
	tool_btn = qobject_cast<QToolButton *>(model_acts_tb->widgetForAction(action_expand_canvas));
	tool_btn->setPopupMode(QToolButton::InstantPopup);

	arrange_menu.addAction(tr("Grid"), this, &MainWindow::arrangeObjects);
	arrange_menu.addAction(tr("Hierarchical"), this, &MainWindow::arrangeObjects);
	arrange_menu.addAction(tr("Scattered"), this, &MainWindow::arrangeObjects);

	models_tbw->tabBar()->setVisible(false);

	//Enables the action to restore session when there are registered session files
	action_restore_session->setEnabled(!prev_session_files.isEmpty());
	welcome_wgt->last_session_tb->setEnabled(action_restore_session->isEnabled());

	this->setFocusPolicy(Qt::WheelFocus);
	model_acts_tb->addWidget(model_nav_wgt);
	model_acts_tb->addSeparator();

	QAction *act_plugins_conf = plugins_config_menu.menuAction();
	model_acts_tb->addAction(plugins_config_menu.menuAction());
	QToolButton *plugins_btn = dynamic_cast<QToolButton *>(model_acts_tb->widgetForAction(plugins_config_menu.menuAction()));
	plugins_btn->setPopupMode(QToolButton::InstantPopup);
	plugins_btn->setIcon(GuiUtilsNs::getIcon("pluginsconfig"));
	plugins_btn->setToolButtonStyle(Qt::ToolButtonIconOnly);

	if(!plugins_tb_acts.isEmpty())
	{
		for(auto &act : plugins_tb_acts)
		{
			model_acts_tb->insertAction(act_plugins_conf, act);
			dynamic_cast<QToolButton *>(model_acts_tb->widgetForAction(act))->setPopupMode(QToolButton::InstantPopup);
		}

		model_acts_tb->addSeparator();
	}

	model_acts_tb->addAction(action_bug_report);
	model_acts_tb->addAction(action_donate);
	model_acts_tb->addAction(action_support);
	model_acts_tb->addAction(action_about);
	model_acts_tb->addAction(action_update_found);

	current_model=nullptr;
	models_tbw->setVisible(false);
	model_objs_parent->setVisible(false);
	oper_list_parent->setVisible(false);
	obj_search_parent->setVisible(false);
	model_valid_parent->setVisible(false);
	bg_saving_wgt->setVisible(false);
	about_wgt->setVisible(false);
	donate_wgt->setVisible(false);
	models_tbw_parent->lower();
	welcome_wgt->lower();
	v_splitter1->lower();

	QVBoxLayout *vlayout = GuiUtilsNs::createVBoxLayout(0, 0, model_objs_parent);
	vlayout->addWidget(model_objs_wgt);

	vlayout = GuiUtilsNs::createVBoxLayout(0, 0, oper_list_parent);
	vlayout->addWidget(oper_list_wgt);

	QHBoxLayout *hlayout = GuiUtilsNs::createHBoxLayout(0, 0, model_valid_parent);
	hlayout->addWidget(model_valid_wgt);

	hlayout = GuiUtilsNs::createHBoxLayout(0, 0, obj_search_parent);
	hlayout->addWidget(obj_finder_wgt);

	models_tbw_parent->resize(QSize(models_tbw_parent->maximumWidth(), models_tbw_parent->height()));

	//Forcing the splitter that handles the bottom widgets to resize its children to their minimum size
	v_splitter1->setSizes({500, 250, 500});

#ifdef Q_OS_MACOS
//	model_acts_tb->removeAction(action_main_menu);
//	action_main_menu->setEnabled(false);
#else
	plugins_config_menu.menuAction()->setIconVisibleInMenu(false);
	main_menu.addMenu(file_menu);
	main_menu.addMenu(edit_menu);
	main_menu.addMenu(canvas_menu);
	main_menu.addMenu(about_menu);
	main_menu.addSeparator();
	main_menu.addAction(action_show_main_menu);

	main_menu.setIcon(GuiUtilsNs::getIcon("mainmenu"));
	main_menu.menuAction()->setText(tr("Main menu"));
	main_menu.menuAction()->setToolTip(tr("Main menu"));
	model_acts_tb->insertAction(action_new_model, main_menu.menuAction());
	dynamic_cast<QToolButton *>(model_acts_tb->widgetForAction(main_menu.menuAction()))->setPopupMode(QToolButton::InstantPopup);
#endif

	QAction *act = recent_models_menu->menuAction();
	act->setObjectName("action_recent_models");
	act->setIcon(GuiUtilsNs::getIcon("loadrecent"));
	act->setText(tr("Recent models"));
	act->setToolTip(tr("Load recently opened model"));
	model_acts_tb->insertAction(action_load_model, act);
	dynamic_cast<QToolButton *>(model_acts_tb->widgetForAction(act))->setPopupMode(QToolButton::InstantPopup);

	QToolButton *btn = nullptr;
	QFont font;

	for(auto &act : tools_acts_tb->actions())
	{
		btn = qobject_cast<QToolButton *>(tools_acts_tb->widgetForAction(act));

		if(!btn)
			continue;

		GuiUtilsNs::configureWidgetFont(btn, GuiUtilsNs::MediumFontFactor);

		/* Setting a name for the action's tool button so it can
		 * be uniquely identified when handling styles via Qt Stylesheets */
		btn->setObjectName(act->objectName() + "_tb");
		btn->setProperty("view_btn", true);
	}

	/* Monitoring the layout requests of the tools toolbar so the buttons
	 * width can be adjusted every time an action is added/removed/hidden
	 * or a button's size hint changes (font, stylesheet, text, etc) */
	tools_acts_tb->installEventFilter(this);

	ToolsActionsCount = tools_acts_tb->actions().size();
	QList<QAction *> actions = model_acts_tb->actions();
	actions.append(tools_acts_tb->actions());

	for(auto &act : actions)
	{
		if(!act->shortcut().toString().isEmpty())
			act->setToolTip(act->toolTip() + QString(" (%1)").arg(act->shortcut().toString()));
	}
}

void MainWindow::handleInitializationFailure(Exception &e)
{
	Messagebox msgbox;

	/* In case of initialization problems related to broken configuration files
			 * We try to restore them so the next initialization can occur without problems */
	msgbox.show(e, tr("Failed to initialize one or more components of the UI due to corrupted or incompatible configuration files. Running the CLI tool to restore the default settings may solve this issue. How do you want to proceed?"),
							Messagebox::Error, Messagebox::YesNoButtons,
							tr("Restore"), tr("Abort"), "",
							GuiUtilsNs::getIconPath("defaults"), GuiUtilsNs::getIconPath("cancel"), "");

	// Running the CLI in config file restoration mode is the user accepts the message box
	if(msgbox.isAccepted())
	{
		QProcess proc;
		proc.setProgram(GlobalAttributes::getPgModelerCLIPath());
		proc.setArguments({ "-cc", "-ff", "--silent" });
		proc.start();
		proc.waitForFinished();

		if(proc.error() != QProcess::UnknownError || proc.exitCode() != 0)
		{
			msgbox.show(tr("The CLI failed to restore the configuration files! \
										 The command executed was: <br/><br/> <strong>%1</strong> \
										 <br/><br/> Error(s) returned: <br/><br/><em>%2</em>")
										 .arg(proc.program() + " " + proc.arguments().join(" "),
													proc.readAllStandardOutput()), Messagebox::Error);
		}
		else
		{
			msgbox.show(tr("The default settings were successfully restored! pgModeler will be restarted now so the configuration files can be correctly loaded."),
									Messagebox::Info);

			// Starting a new instance of pgModeler (detached)
			proc.setProgram(GlobalAttributes::getPgModelerAppPath());
			proc.setArguments({});
			proc.startDetached();
			proc.waitForFinished();
		}
	}
}

void MainWindow::createMainWidgets()
{
	try
	{
		layers_cfg_wgt = new LayersConfigWidget(this);
		layers_cfg_wgt->setVisible(false);

		changelog_wgt  = new ChangelogWidget(this);
		changelog_wgt->setVisible(false);

		scene_info_wgt = new SceneInfoWidget(this);
		scene_info_wgt->setObjectName("scene_info_wgt");

		QHBoxLayout *hbox = GuiUtilsNs::createHBoxLayout({ 0, GuiUtilsNs::LtMargin, 0, 0 },
																										 0, scene_info_parent);
		hbox->addWidget(scene_info_wgt);

		welcome_wgt = createViewWidget<WelcomeWidget>(WelcomeView, "welcome_wgt");
		model_export_wgt = createViewWidget<ModelExportWidget>(ExportView, "model_export_wgt");
		configuration_wgt = createViewWidget<ConfigurationWidget>(ConfigureView, "configuration_wgt");

		fix_tools_wgt = createViewWidget<FixToolsWidget>(FixView, "fix_tools_wgt");

		model_nav_wgt = new ModelNavigationWidget(this);
		model_nav_wgt->setObjectName("model_nav_wgt");

		about_wgt = new AboutWidget(this);
		donate_wgt = new DonateWidget(this);
		restoration_form = new ModelRestorationForm(nullptr, Qt::Dialog | Qt::WindowTitleHint | Qt::WindowMinMaxButtonsHint | Qt::WindowCloseButtonHint);

	#ifdef NO_UPDATE_CHECK
		update_notifier_wgt = nullptr;
	#else
		update_notifier_wgt = new UpdateNotifierWidget(this);
		update_notifier_wgt->setVisible(false);
	#endif

		oper_list_wgt = new OperationListWidget;
		model_objs_wgt = new ModelObjectsWidget;
		overview_wgt = new ModelOverviewWidget;
		model_valid_wgt = new ModelValidationWidget;
		obj_finder_wgt = new ObjectSearchWidget;
	}
	catch(Exception &e)
	{
		handleInitializationFailure(e);
		throw Exception(e.getErrorMessage(), e.getErrorCode(),PGM_FUNC,PGM_FILE,PGM_LINE, &e);
	}
}

void MainWindow::loadConfigurations()
{
	try
	{
		configuration_wgt->loadConfiguration();

		PluginsConfigWidget *plugins_conf_wgt = configuration_wgt->getConfigurationWidget<PluginsConfigWidget>();
		plugins_conf_wgt->initPlugins(this);

		plugins_tb_acts = PgModelerGuiPlugin::getPluginsActions(PgModelerGuiPlugin::ToolbarAction);

		for(auto &act : PgModelerGuiPlugin::getPluginsActions(PgModelerGuiPlugin::ConfigAction))
			plugins_config_menu.addAction(act);

		plugins_config_menu.setEnabled(!plugins_config_menu.isEmpty());

		QAction *action_plugins_config = plugins_config_menu.menuAction();
		action_plugins_config->setText(tr("Plug-ins"));
		action_plugins_config->setToolTip(tr("Access the loaded plug-ins settings"));
		action_plugins_config->setEnabled(!plugins_config_menu.isEmpty());
		action_plugins_config->setIcon(GuiUtilsNs::getIcon("pluginsconfig"));

		//Configuring the widget visibility according to the configurations
		for(auto &itr : GeneralConfigWidget::getConfigurationParams())
		{
			if(itr.second.count(Attributes::Path)!=0)
			{
				//Storing the file of a previous session
				if(itr.first.contains(Attributes::File) &&
						!itr.second[Attributes::Path].isEmpty())
					prev_session_files.append(itr.second[Attributes::Path]);

				//Creating the recent models menu
				else if(itr.first.contains(Attributes::Recent) &&
						!itr.second[Attributes::Path].isEmpty())
					recent_models.append(itr.second[Attributes::Path]);
			}
		}
	}
	catch(Exception &e)
	{
		handleInitializationFailure(e);
		throw Exception(e.getErrorMessage(), e.getErrorCode(),PGM_FUNC,PGM_FILE,PGM_LINE, &e);
	}
}

void MainWindow::connectSignalsToSlots()
{
	connect(welcome_wgt->new_tb, &QToolButton::clicked, this, [this]() {
		__trycatch( addModel(); )
	});

	connect(welcome_wgt->load_tb, &QToolButton::clicked, this, qOverload<>(&MainWindow::loadModel));
	connect(welcome_wgt->last_session_tb, &QToolButton::clicked, this, &MainWindow::restoreLastSession);
	connect(welcome_wgt->support_tb, &QToolButton::clicked, this, &MainWindow::openSupport);

#ifndef NO_UPDATE_CHECK
	connect(update_notifier_wgt, &UpdateNotifierWidget::s_updateAvailable, action_update_found, &QAction::setVisible, Qt::QueuedConnection);
	connect(update_notifier_wgt, &UpdateNotifierWidget::s_updateAvailable, action_update_found, &QAction::setChecked, Qt::QueuedConnection);
	connect(update_notifier_wgt, &UpdateNotifierWidget::s_hideRequested, action_update_found, &QAction::toggle, Qt::QueuedConnection);
	connect(action_update_found, &QAction::toggled, this, &MainWindow::toggleUpdateNotifier, Qt::QueuedConnection);
	connect(action_check_update, &QAction::triggered, update_notifier_wgt, &UpdateNotifierWidget::checkForUpdate);
#endif

	connect(action_about, &QAction::toggled, this, &MainWindow::toggleAboutWidget);
	connect(about_wgt, &AboutWidget::s_hideRequested, action_about, &QAction::toggle);

	connect(action_donate, &QAction::toggled, this, &MainWindow::toggleDonateWidget);
	connect(donate_wgt, &DonateWidget::s_hideRequested, action_donate, &QAction::toggle);

	connect(action_restore_session, &QAction::triggered, this, &MainWindow::restoreLastSession);
	connect(action_exit, &QAction::triggered, this, &MainWindow::close);

	connect(action_new_model, &QAction::triggered, this, [this]() {
		__trycatch( addModel(); )
	});

	connect(action_close_model, &QAction::triggered, this, [this](){
		closeModel();
	});

	connect(action_support, &QAction::triggered, this, &MainWindow::openSupport);

	connect(action_inc_zoom, &QAction::triggered, this, &MainWindow::applyZoom);
	connect(action_dec_zoom, &QAction::triggered, this, &MainWindow::applyZoom);
	connect(action_normal_zoom, &QAction::triggered, this, &MainWindow::applyZoom);

	connect(action_load_model, &QAction::triggered, this, qOverload<>(&MainWindow::loadModel));

	connect(action_save_model, &QAction::triggered, this, [this]() {
		__trycatch( saveModel(); )
	});

	connect(action_save_as, &QAction::triggered, this, [this]() {
		__trycatch( saveModel(); )
	});

	connect(action_save_all, &QAction::triggered, this, &MainWindow::saveAllModels);
	connect(oper_list_wgt, &OperationListWidget::s_operationExecuted, this, &MainWindow::updateDockWidgets);
	connect(oper_list_wgt, &OperationListWidget::s_operationListUpdated, this, &MainWindow::__updateToolsState);

	connect(oper_list_wgt, &OperationListWidget::s_operationExecuted, this, [this]() {
		/* Everytime an operation is executed in the operation history
		 * we have to adjust (update) the scene rect to reflect an eventual
		 * new scene size due to the restoration of objects' positions */
		if(current_model)
			current_model->adjustSceneRect(false);
	});

	connect(action_undo, &QAction::triggered, oper_list_wgt, &OperationListWidget::undoOperation);
	connect(action_redo, &QAction::triggered, oper_list_wgt, &OperationListWidget::redoOperation);

	connect(model_nav_wgt, &ModelNavigationWidget::s_modelCloseRequested, this, [this](int idx){
		closeModel(idx);
	});

	connect(model_nav_wgt, &ModelNavigationWidget::s_currentModelChanged, this, &MainWindow::setCurrentModel);

	connect(action_print, &QAction::triggered, this, &MainWindow::printModel);

	connect(oper_list_wgt, &OperationListWidget::s_operationExecuted, overview_wgt, qOverload<>(&ModelOverviewWidget::updateOverview));
	connect(oper_list_wgt, &OperationListWidget::s_operationExecuted, layers_cfg_wgt, &LayersConfigWidget::updateLayersRects);
	connect(layers_cfg_wgt, &LayersConfigWidget::s_activeLayersChanged, overview_wgt, qOverload<>(&ModelOverviewWidget::updateOverview));

	connect(configuration_wgt, &ConfigurationWidget::s_configurationChanged, this, &MainWindow::applyConfigurations);
	connect(configuration_wgt, &ConfigurationWidget::s_configurationReverted, this, [this]() {
		updateConnections(true);
	});

	connect(&model_save_timer, &QTimer::timeout, this, &MainWindow::saveAllModels);

	/* Configuring the view switching actions slots.
	 * ATTENTION: The order of the actions in the list below
	 * must match the enum MWViewsId otherwise the views will
	 * be switched in the wrong order when the user activate
	 * one of the actions */
	view_actions.insert({
		{ WelcomeView, action_welcome },
		{ DesignView , action_design },
		{ ExportView, action_export },
		{ FixView, action_fix},
		{ ConfigureView, action_configure }
	});

	for(auto [vw_id, act] : view_actions.asKeyValueRange())
	{
		act->setData(vw_id);
		connect(act, &QAction::toggled, this, qOverload<bool>(&MainWindow::changeCurrentView));
	}

	connect(this, &MainWindow::s_modelAdded, this, &MainWindow::updateModelSelectors);
	connect(this, &MainWindow::s_modelClosed, this, &MainWindow::updateModelSelectors);
	connect(this, &MainWindow::s_modelSaved, this, &MainWindow::updateModelSelectors);

	connect(action_bug_report, &QAction::triggered, this, &MainWindow::reportBug);
	connect(action_compact_view, &QAction::triggered, this, &MainWindow::toggleCompactView);

	connect(objects_btn, &QPushButton::toggled, model_objs_parent, &QWidget::setVisible);
	connect(objects_btn, &QPushButton::toggled, model_objs_wgt, &ModelObjectsWidget::setVisible);
	connect(objects_btn, &QPushButton::toggled, this, &MainWindow::showRightWidgetsBar);
	connect(model_objs_wgt, qOverload<bool>(&ModelObjectsWidget::s_visibilityChanged), objects_btn, &QPushButton::setChecked);
	connect(model_objs_wgt, qOverload<bool>(&ModelObjectsWidget::s_visibilityChanged), this, &MainWindow::showRightWidgetsBar);

	connect(operations_btn, &QPushButton::toggled, oper_list_parent, &QWidget::setVisible);
	connect(operations_btn, &QPushButton::toggled, oper_list_wgt, &OperationListWidget::setVisible);
	connect(operations_btn, &QPushButton::toggled, this, &MainWindow::showRightWidgetsBar);
	connect(oper_list_wgt, &OperationListWidget::s_hideRequested, operations_btn, &QPushButton::toggle);
	connect(oper_list_wgt, &OperationListWidget::s_hideRequested, this, &MainWindow::showRightWidgetsBar);

	connect(validation_btn, &QPushButton::toggled, model_valid_parent, &QWidget::setVisible);
	connect(validation_btn, &QPushButton::toggled, model_valid_wgt, &ModelValidationWidget::setVisible);
	connect(validation_btn, &QPushButton::toggled, this, &MainWindow::showBottomWidgetsBar);
	connect(model_valid_wgt, &ModelValidationWidget::s_hideRequested, validation_btn, &QPushButton::toggle);
	connect(model_valid_wgt, &ModelValidationWidget::s_hideRequested, this, &MainWindow::showBottomWidgetsBar);

	connect(search_obj_btn, &QPushButton::toggled, obj_search_parent, &QWidget::setVisible);
	connect(search_obj_btn, &QPushButton::toggled, obj_finder_wgt, &ObjectSearchWidget::setVisible);
	connect(search_obj_btn, &QPushButton::toggled, this, &MainWindow::showBottomWidgetsBar);
	connect(obj_finder_wgt, &ObjectSearchWidget::s_hideRequested, search_obj_btn, &QPushButton::toggle);
	connect(obj_finder_wgt, &ObjectSearchWidget::s_hideRequested, this, &MainWindow::showBottomWidgetsBar);

	connect(model_valid_wgt, &ModelValidationWidget::s_validationInProgress, this->main_menu_mb, &QMenu::setDisabled);
	connect(model_valid_wgt, &ModelValidationWidget::s_validationInProgress, model_acts_tb, &QToolBar::setDisabled);
	connect(model_valid_wgt, &ModelValidationWidget::s_validationInProgress, tools_acts_tb, &QToolBar::setDisabled);
	connect(model_valid_wgt, &ModelValidationWidget::s_validationInProgress, models_tbw, &QTabWidget::setDisabled);
	connect(model_valid_wgt, &ModelValidationWidget::s_validationInProgress, oper_list_wgt, &OperationListWidget::setDisabled);
	connect(model_valid_wgt, &ModelValidationWidget::s_validationInProgress, model_objs_wgt, &ModelObjectsWidget::setDisabled);
	connect(model_valid_wgt, &ModelValidationWidget::s_validationInProgress, obj_finder_wgt, &ObjectSearchWidget::setDisabled);
	connect(model_valid_wgt, &ModelValidationWidget::s_validationInProgress, models_tbw, &QTabWidget::setDisabled);

	/* scene_info_wgt (scene/segmentation switching) and side_widgets_stw (the dock area shared by
	 * model objects/operations list and plugin widgets, see installPluginWidgets()) must also be
	 * disabled: either one lets the user apply changes to the model while it's being validated,
	 * which isn't accounted for by the validation pass already running */
	connect(model_valid_wgt, &ModelValidationWidget::s_validationInProgress, scene_info_wgt, &SceneInfoWidget::setDisabled);
	connect(model_valid_wgt, &ModelValidationWidget::s_validationInProgress, side_widgets_stw, &QStackedWidget::setDisabled);
	connect(model_valid_wgt, &ModelValidationWidget::s_validationInProgress, this, &MainWindow::stopSaveTimers);
	connect(model_valid_wgt, &ModelValidationWidget::s_validationInProgress, layers_btn, &QToolButton::setDisabled);
	connect(model_valid_wgt, &ModelValidationWidget::s_validationInProgress, layers_cfg_wgt, &LayersConfigWidget::close);
	connect(model_valid_wgt, &ModelValidationWidget::s_validationInProgress, changelog_btn, &QToolButton::setDisabled);
	connect(model_valid_wgt, &ModelValidationWidget::s_validationInProgress, changelog_wgt, &ChangelogWidget::close);

	connect(model_valid_wgt, &ModelValidationWidget::s_validationCanceled, this, [this](){
		pending_op = NoPendingOp;
	});

	connect(model_valid_wgt, &ModelValidationWidget::s_validationFinished, this, [this](bool val_err) {
		QTimer::singleShot(1000, this, [val_err, this](){
			executePendingOperation(val_err);
		});
	});
	connect(model_valid_wgt, &ModelValidationWidget::s_fixApplied, this, &MainWindow::removeOperations, Qt::QueuedConnection);
	connect(model_valid_wgt, &ModelValidationWidget::s_graphicalObjectsUpdated, model_objs_wgt, &ModelObjectsWidget::updateObjectsView, Qt::QueuedConnection);

	connect(layers_btn, &QToolButton::toggled, this, &MainWindow::toggleLayersWidget);
	connect(layers_cfg_wgt, &LayersConfigWidget::s_visibilityChanged, layers_btn, &QToolButton::setChecked);

	connect(changelog_btn, &QToolButton::toggled, this, &MainWindow::toggleChangelogWidget);
	connect(changelog_wgt, &ChangelogWidget::s_visibilityChanged, changelog_btn, &QToolButton::setChecked);

	connect(&tmpmodel_save_timer, &QTimer::timeout, this, &MainWindow::saveTemporaryModels);

	connect(model_valid_wgt, &ModelValidationWidget::s_connectionsUpdateRequested, this, [this](){
		updateConnections(true);
	});

	connect(model_export_wgt, &ModelExportWidget::s_exportStarted, this, [this](){
		stopSaveTimers(true);
	});

	connect(model_export_wgt, &ModelExportWidget::s_exportFinished, this, [this](){
		stopSaveTimers(false);
	});

	connect(fix_tools_wgt, &FixToolsWidget::s_modelLoadRequested,
					this, qOverload<const QString &>(&MainWindow::loadModel),
					Qt::QueuedConnection);

#ifndef Q_OS_MACOS
	connect(action_show_main_menu, &QAction::triggered, this, &MainWindow::showMainMenu);
	connect(action_hide_main_menu, &QAction::triggered, this, &MainWindow::showMainMenu);
#endif
}

void MainWindow::restoreTemporaryModels()
{
	QStringList ignored_files;

	/* If we have loaded models prior the execution of the restoration form
	 * (e.g, the user has started pgModeler from a double click on a .dbm file)
	 * we just need to ignore their temp files so the restoration form shows just files
	 * created on a previous session */
	for(int idx = 0; idx < models_tbw->count(); idx++)
		ignored_files += QFileInfo(dynamic_cast<ModelWidget *>(models_tbw->widget(idx))->getTempFilename()).fileName();

	GuiUtilsNs::resizeWidget(restoration_form);
	restoration_form->setIgnoredFiles(ignored_files);

	//Restore temporary models (if exists)
	if(restoration_form->hasTemporaryModels())
	{
		restoration_form->exec();

		if(restoration_form->result()==QDialog::Accepted)
		{
			ModelWidget *model=nullptr;
			QString model_file;
			QStringList tmp_models=restoration_form->getSelectedModels();

			while(!tmp_models.isEmpty())
			{
				try
				{
					model_file=tmp_models.front();
					tmp_models.pop_front();
					this->addModel(model_file);

					//Get the model widget generated from file
					model=dynamic_cast<ModelWidget *>(models_tbw->widget(models_tbw->count()-1));

					//Set the model as modified forcing the user to save when the autosave timer ends
					model->setModified(true);
					model->filename.clear();
					restoration_form->removeTemporaryModel(model_file);
				}
				catch(Exception &e)
				{
					//Destroy the temp file if the "keep  models" isn't checked
					if(!restoration_form->keep_models_chk->isChecked())
						restoration_form->removeTemporaryModel(model_file);

					//A user-initiated cancellation isn't an error -- see DatabaseModel::loadModel()
					if(e.getErrorCode() != ErrorCode::OperationCancelled)
						Messagebox::error(e, PGM_FUNC, PGM_FILE, PGM_LINE);
				}
			}
		}
	}
}

bool MainWindow::isToolButtonsChecked(QHBoxLayout *layout, const QWidgetList &ignored_wgts)
{
	int i = 0;
	bool show = false;
	QAbstractButton * btn = nullptr;

	//This is currently the only way to enumerate widgets inside a layout.
	//See https://stackoverflow.com/a/27225570/7359123
	while(layout && layout->itemAt(i) && !show)
	{
		btn = dynamic_cast<QAbstractButton *>(layout->itemAt(i)->widget());
		i++;

		if(ignored_wgts.contains(btn))
			continue;

		if(btn && btn->isChecked())
			return true;
	}

	return false;
}

void MainWindow::showRightWidgetsBar()
{
	right_wgt_bar->setVisible(isToolButtonsChecked(vert_wgts_btns_layout));
}

void MainWindow::showBottomWidgetsBar()
{
	bottom_wgt_bar->setVisible(isToolButtonsChecked(horiz_wgts_btns_layout, {layers_btn, changelog_btn}));
}

void MainWindow::restoreLastSession()
{
	/* Loading the files from the previous session. The session will be restored only
	if pgModeler is not on model restore mode or pgModeler is not opening a model clicked by user
	o the file manager */
	if(QApplication::arguments().size() <= 1 &&
			!prev_session_files.isEmpty() && restoration_form->result()==QDialog::Rejected)
	{
		try
		{
			qApp->setOverrideCursor(Qt::WaitCursor);

			for(auto &file : prev_session_files)
			{
				if(!file.endsWith(GlobalAttributes::DbModelExt))
				{
					emit s_modelLoadRequested(file);
					continue;
				}

				this->addModel(file);
			}

			prev_session_files.clear();
			action_restore_session->setEnabled(false);
			welcome_wgt->last_session_tb->setEnabled(false);
			qApp->restoreOverrideCursor();
		}
		catch(Exception &e)
		{
			//A user-initiated cancellation isn't an error -- see DatabaseModel::loadModel()
			if(e.getErrorCode() != ErrorCode::OperationCancelled)
				Messagebox::error(e, PGM_FUNC, PGM_FILE, PGM_LINE);
		}
	}
}

void MainWindow::stopSaveTimers(bool value)
{
	if(value)
	{
		tmpmodel_save_timer.stop();
		model_save_timer.stop();
	}
	else
	{
		tmpmodel_save_timer.start();

		if(model_save_timer.interval() < InfinityInterval)
			model_save_timer.start();
	}
}

void MainWindow::startOtherTimers()
{
	static bool started = false;

	if(started)
		return;

	std::map<QString, attribs_map >confs = GeneralConfigWidget::getConfigurationParams();

	started = true;
	QTimer::singleShot(1000, this, &MainWindow::restoreTemporaryModels);

	#ifdef NO_UPDATE_CHECK
		#warning "NO UPDATE CHECK: Update checking is disabled."
	#else
		//Enabling update check at startup
		if(confs[Attributes::Configuration][Attributes::CheckUpdate]==Attributes::True)
		{
			update_notifier_wgt->setCheckVersions(confs[Attributes::Configuration][Attributes::CheckVersions]);
			QTimer::singleShot(15000, update_notifier_wgt, &UpdateNotifierWidget::checkForUpdate);
		}
	#endif

	#ifdef CHECK_CURR_VER
		//Showing the donate widget in the first run or if the version registered in the file diverges from the current
		if(confs[Attributes::Configuration][Attributes::FirstRun] != Attributes::False ||
			 confs[Attributes::Configuration][Attributes::PgModelerVersion] != GlobalAttributes::PgModelerVersion)
			QTimer::singleShot(1000, action_donate, &QAction::trigger);
	#endif
}

void MainWindow::resizeEvent(QResizeEvent *)
{
	// The window can be resized before createMainWidgets() allocates these widgets
	if(!welcome_wgt || !layers_cfg_wgt || !changelog_wgt)
		return;

	welcome_wgt->move((bg_widget->width() / 2) - (welcome_wgt->width() / 2),
										(bg_widget->height() / 2) - (welcome_wgt->height() / 2));

	action_about->setChecked(false);
	action_donate->setChecked(false);
	action_update_found->setChecked(false);

	toggleLayersWidget(layers_cfg_wgt->isVisible());
	toggleChangelogWidget(changelog_wgt->isVisible());
}

void MainWindow::showEvent(QShowEvent *event)
{
	if(!event->spontaneous())
		startOtherTimers();
}

bool MainWindow::eventFilter(QObject *object, QEvent *event)
{
	if(object == tools_acts_tb && event->type() == QEvent::LayoutRequest)
		adjustToolsButtonsWidth();

	return QMainWindow::eventFilter(object, event);
}

void MainWindow::closeEvent(QCloseEvent *event)
{
	/* pgModeler will not close when one of the
	 * threaded operations (validation, import, diff, export)
	 * is still running */
	if(model_valid_wgt->isThreadRunning() ||
		 model_export_wgt->isThreadRunning() ||
		 fix_tools_wgt->isToolRunning())
		event->ignore();
	else
	{
		GeneralConfigWidget *conf_wgt = configuration_wgt->getConfigurationWidget<GeneralConfigWidget>();

		//Stops the saving timers as well the temp. model saving thread before close pgmodeler
		model_save_timer.stop();
		tmpmodel_save_timer.stop();
		plugins_config_menu.clear();

		//If not in demo version there is no confirmation before close the software
		Messagebox msg_box;

		//Checking if there is modified models and ask the user to save them before close the application
		if(models_tbw->count() > 0)
		{
			QStringList model_names;
			ModelWidget *model = nullptr;

			action_design->trigger();

			for(auto &model : models_tbw->findChildren<ModelWidget *>())
			{
				if(model->isModified())
					model_names.push_back(QString("<strong>%1</strong>").arg(model->getDatabaseModel()->getName()));
			}

			if(!model_names.isEmpty() &&
					conf_wgt->getConfigurationParam(Attributes::Configuration, Attributes::AlertUnsavedModels) != Attributes::False)
			{
				msg_box.setCustomOptionText(tr("Always close without alerting me next time."));
				msg_box.show(tr("Unsaved model(s)"),
										 tr("The following models were modified but not saved: %1. Do you really want to quit pgModeler?").arg(model_names.join(", ")),
										 Messagebox::Confirm, Messagebox::YesNoButtons, false);

				conf_wgt->appendConfigurationSection(Attributes::Configuration,
																						 {{ Attributes::AlertUnsavedModels,
																								msg_box.isCustomOptionChecked() ? Attributes::False : Attributes::True }});

				/* If the user rejects the message box the close event will be aborted
				 * causing pgModeler not to be finished */
				if(msg_box.isRejected())
					event->ignore();
			}
		}

		if(!event->isAccepted())
			return;

		/* If we have any uncommited config changes, we discard them
		 * reloading the original ones */
		configuration_wgt->discardConfiguration<GeneralConfigWidget>();
		GeneralConfigWidget::saveWidgetGeometry(this);

		QString param_id;
		attribs_map attribs;
		ModelWidget *model = nullptr;

		this->overview_wgt->close();		

		attribs[Attributes::PgModelerVersion]=GlobalAttributes::PgModelerVersion;
		attribs[Attributes::FirstRun]=Attributes::False;

		attribs[Attributes::CompactView]=action_compact_view->isChecked() ? Attributes::True : "";
		attribs[Attributes::ShowMainMenu]=main_menu_mb->isVisible() ? Attributes::True : "";

		conf_wgt->appendConfigurationSection(Attributes::Configuration, attribs);
		attribs.clear();

		//Remove the references to old session
		conf_wgt->removeConfigurationSection(QRegularExpression(QString("(%1)([0-9])+").arg(Attributes::File)));

		//Saving the session
		QString filename;

		for(auto i = 0; i < models_tbw->count(); i++)
		{
			model = dynamic_cast<ModelWidget *>(models_tbw->widget(i));
			filename = model->getFilename();

			/* Models loaded from temporary dir are not included in the session
			 * since they are removed once pgModeler is closed */
			if(filename.isEmpty() || filename.contains(GlobalAttributes::getTemporaryPath()))
				filename = model->property(ModelWidget::AltFilename).toString();

			if(!filename.isEmpty())
			{
				param_id = QString("%1%2").arg(Attributes::File).arg(i);
				attribs[Attributes::Id] = param_id;
				attribs[Attributes::Path] = filename;
				conf_wgt->setConfigurationSection(param_id, attribs);
				attribs.clear();
			}
		}

		//Saving recent models list
		if(!recent_models.isEmpty())
		{
			int i = 0;
			QString param_id;
			attribs_map attribs;

			for(auto &rec_model : recent_models)
			{
				param_id = QString("%1%2").arg(Attributes::Recent, QString::number(i++).rightJustified(2, '0'));
				attribs[Attributes::Id] = param_id;
				attribs[Attributes::Path] = rec_model;
				conf_wgt->setConfigurationSection(param_id, attribs);
				attribs.clear();
			}

			recent_models_menu->clear();
		}
		else
			conf_wgt->removeConfigurationSection(QRegularExpression(QString("(%1)(.)+").arg(Attributes::Recent)));

		//Saving dock widgets settings
		storeDockWidgetsSettings();

		conf_wgt->saveConfiguration();
		restoration_form->removeTemporaryFiles(true);
		qApp->quit();
	}
}

void MainWindow::updateConnections(bool force)
{
	bool need_update = force;

	if(!force)
	{
		need_update = model_valid_wgt->connections_cmb->count() == 0 ||
		              model_export_wgt->connections_cmb->count() == 0;
	}

	if(need_update)
	{
		if(sender() != model_valid_wgt)
			model_valid_wgt->updateConnections();

		if(sender() != model_export_wgt)
			model_export_wgt->updateConnections();
	}
}

void MainWindow::saveTemporaryModels()
{
	try
	{
		ModelWidget *model=nullptr;
		int count=models_tbw->count();

		if(count > 0)
		{
			qApp->setOverrideCursor(Qt::WaitCursor);
			scene_info_parent->setVisible(false);
			bg_saving_wgt->setVisible(true);
			bg_saving_pb->setValue(0);
			bg_saving_wgt->repaint();

			for(int i=0; i < count; i++)
			{
				model=dynamic_cast<ModelWidget *>(models_tbw->widget(i));
				bg_saving_pb->setValue(((i+1)/static_cast<double>(count)) * 100);

				if(model->isModified())
					model->getDatabaseModel()->saveModel(model->getTempFilename(), SchemaParser::XmlCode);
			}

			bg_saving_pb->setValue(100);
			bg_saving_wgt->setVisible(false);
			scene_info_parent->setVisible(true);
			qApp->restoreOverrideCursor();
		}

		tmpmodel_save_timer.start();
	}
	catch(Exception &e)
	{
		Messagebox::error(e, PGM_FUNC, PGM_FILE, PGM_LINE);
		tmpmodel_save_timer.start();
	}
}

void MainWindow::clearRecentModelsMenu(bool missing_only)
{
	if(missing_only)
	{
		for(auto &act : recent_models_menu->actions())
		{
			if(act->isSeparator() || act->data().toString().isEmpty())
				continue;

			if(act->font().strikeOut())
				recent_models.removeAll(act->data().toString());
		}
	}
	else
		recent_models.clear();

	updateRecentModelsMenu();
}

void MainWindow::validateRecentModelsActions()
{
	QFont fnt;
	QFileInfo fi;

	for(auto &act : recent_models_menu->actions())
	{
		fi.setFile(act->data().toString());

		if(act->isSeparator() || fi.fileName().isEmpty())
			continue;

		fnt = act->font();
		fnt.setStrikeOut(!fi.exists() || !fi.isReadable() || !fi.isFile());
		act->setFont(fnt);
		act->setToolTip(fi.absoluteFilePath() +
										(fnt.strikeOut() ? tr(" (not accessible)") : ""));
	}
}

void MainWindow::updateRecentModelsMenu()
{
	QAction *act = nullptr;
	QFileInfo fi;
	QString dbm_ext = GlobalAttributes::DbModelExt;

	dbm_ext.remove('.');
	recent_models_menu->setToolTipsVisible(true);
	recent_models_menu->clear();
	recent_models.removeDuplicates();

	while(recent_models.size() > GeneralConfigWidget::MaxRecentModels)
		recent_models.pop_front();

	for(auto &recent_mdl : recent_models)
	{
		fi.setFile(recent_mdl);

		act = recent_models_menu->addAction(fi.fileName(), this, &MainWindow::loadModelFromAction);
		act->setToolTip(recent_mdl);
		act->setData(recent_mdl);

		if(fi.suffix() == dbm_ext)
			act->setIcon(GuiUtilsNs::getIcon("dbmfile"));
		else
		{
			if(recent_models_icons.contains(fi.suffix()))
				act->setIcon(recent_models_icons[fi.suffix()]);
		}
	}

	validateRecentModelsActions();

	if(!recent_models_menu->isEmpty())
	{
		recent_models_menu->addSeparator();
		recent_models_menu->addAction(clear_recent_menu.menuAction());
	}

	recent_models_menu->menuAction()->setEnabled(!recent_models_menu->isEmpty());
	welcome_wgt->recent_tb->setEnabled(recent_models_menu->menuAction()->isEnabled());
	welcome_wgt->recent_tb->setMenu(recent_models_menu->isEmpty() ? nullptr : recent_models_menu);
}

void MainWindow::loadModelFromAction()
{
	QAction *act=dynamic_cast<QAction *>(sender());

	if(act)
	{
		QString filename=act->data().toString();

		try
		{
			qApp->setOverrideCursor(Qt::WaitCursor);
			addModel(filename);
			registerRecentModel(filename);
			qApp->restoreOverrideCursor();
		}
		catch(Exception &e)
		{
			//qApp->restoreOverrideCursor();

			if(QFileInfo::exists(filename))
				showFixMessage(e, filename);
			//A user-initiated cancellation isn't an error -- see DatabaseModel::loadModel()
			else if(e.getErrorCode() != ErrorCode::OperationCancelled)
				Messagebox::error(e, PGM_FUNC, PGM_FILE, PGM_LINE);
		}
	}
}

void MainWindow::addModel(const QString &filename, int model_idx)
{
	try
	{
		ModelWidget *model_wgt = nullptr;
		QString obj_name, tab_name, str_aux;
		Schema *public_sch = nullptr;
		bool start_timers = (models_tbw->count() == 0);

		//Set a name for the tab widget
		str_aux = QString("%1").arg(models_tbw->count());
		obj_name = "model_";
		obj_name += str_aux;
		tab_name = obj_name;

		model_wgt = new ModelWidget;
		model_wgt->setObjectName(obj_name);

		//Add the tab to the tab widget
		obj_name = model_wgt->db_model->getName();

		models_tbw->blockSignals(true);
		models_tbw->setUpdatesEnabled(false);

		if(model_idx < 0)
			model_idx = models_tbw->addTab(model_wgt, obj_name);
		else		
			model_idx = models_tbw->insertTab(model_idx, model_wgt, obj_name);

		models_tbw->setCurrentIndex(model_idx);
		models_tbw->blockSignals(false);
		models_tbw->currentWidget()->layout()->setContentsMargins(0,0,0,0);

		//Creating the system objects (public schema and languages C, SQL and pgpgsql)
		model_wgt->db_model->createSystemObjects(filename.isEmpty());

		if(filename.isEmpty())
			model_wgt->updateSceneLayers();
		else
		{
			try
			{
				// Segmentation-mode suggestion (see ModelWidget::checkAlternateSegmentation()) applies only here
				model_wgt->loadModel(filename, true);
				models_tbw->setTabToolTip(models_tbw->currentIndex(), filename);

				//Get the "public" schema and set as system object
				public_sch = dynamic_cast<Schema *>(model_wgt->db_model->getObject("public", ObjectType::Schema));

				if(public_sch)
					public_sch->setSystemObject(true);

				model_wgt->restoreLastCanvasPosition();

				//Making a copy of the loaded database model file as the first version of the temp. model
				QFile::copy(filename, model_wgt->getTempFilename());
			}
			catch(Exception &e)
			{
				models_tbw->setUpdatesEnabled(true);
				welcome_wgt->update();

				models_tbw->removeTab(models_tbw->indexOf(model_wgt));
				model_wgt->setParent(nullptr);

				//Destroy the temp file generated by allocating a new model widget
				restoration_form->removeTemporaryModel(model_wgt->getTempFilename());
				updateToolsState(true);

				delete model_wgt;
				throw Exception(e.getErrorMessage(),e.getErrorCode(),PGM_FUNC,PGM_FILE,PGM_LINE, &e);
			}
		}

		model_nav_wgt->insertModel(model_wgt, model_idx);

		models_tbw->setUpdatesEnabled(true);
		models_tbw->setVisible(true);

		setCurrentModel();
		model_wgt->setModified(false);
		model_wgt->db_model->setInvalidated(false);

		if(start_timers)
			stopSaveTimers(false);

		action_save_model->setEnabled(false);

		if(action_align_grid->isChecked())
			current_model->alignObjectsToGrid();

		emit s_modelAdded(model_wgt);
	}
	catch(Exception &e)
	{
		if(model_idx >= 0)
			closeModel(model_idx, false);

		throw Exception(e.getErrorMessage(),e.getErrorCode(),PGM_FUNC,PGM_FILE,PGM_LINE, &e);
	}
}

void MainWindow::addModel(ModelWidget *model_wgt)
{
	try
	{
		if(!model_wgt)
			throw Exception(ErrorCode::AsgNotAllocattedObject, PGM_FUNC, PGM_FILE, PGM_LINE);

		if(model_wgt->parent())
			throw Exception(ErrorCode::AsgWidgetAlreadyHasParent, PGM_FUNC, PGM_FILE, PGM_LINE);

		model_nav_wgt->addModel(model_wgt);
		models_tbw->blockSignals(true);
		models_tbw->addTab(model_wgt, model_wgt->getDatabaseModel()->getName());
		models_tbw->setCurrentIndex(models_tbw->count() - 1);
		models_tbw->blockSignals(false);

		setCurrentModel();
		models_tbw->currentWidget()->layout()->setContentsMargins(0,0,0,0);

		if(action_align_grid->isChecked())
			current_model->alignObjectsToGrid();

		emit s_modelAdded(model_wgt);
	}
	catch(Exception &e)
	{
		throw Exception(e.getErrorMessage(), e.getErrorCode(), PGM_FUNC, PGM_FILE, PGM_LINE, &e);
	}
}

int MainWindow::getModelCount()
{
	return models_tbw->count();
}

ModelWidget *MainWindow::getModel(int idx)
{
	if(idx < 0 || idx > models_tbw->count())
		throw Exception(ErrorCode::RefObjectInvalidIndex,PGM_FUNC,PGM_FILE,PGM_LINE);

	return dynamic_cast<ModelWidget *>(models_tbw->widget(idx));
}

void MainWindow::showMainMenu()
{
	main_menu.menuAction()->setVisible(sender()!=action_show_main_menu);
	main_menu_mb->setVisible(sender()==action_show_main_menu);

	if(sender()!=action_show_main_menu)
		file_menu->removeAction(action_hide_main_menu);
	else
		file_menu->addAction(action_hide_main_menu);
}

void MainWindow::setCurrentModel(int idx)
{
	ModelWidget *prev_model = current_model;

	if(idx < 0 || idx >= models_tbw->count())
		current_model = dynamic_cast<ModelWidget *>(models_tbw->currentWidget());
	else
		current_model = dynamic_cast<ModelWidget *>(models_tbw->widget(idx));

	if(prev_model && (prev_model == current_model))
		return;

	/* scene_info_wgt is a single persistent widget shared by every tab, but its scene/segmentation
	 * controls forward user edits straight to whichever ModelWidget is "current" at connection time
	 * -- unlike the model-to-widget signals below (Qt::UniqueConnection only dedupes identical
	 * sender/signal/receiver/slot tuples, it doesn't drop a *previous* receiver), so the old model
	 * must be explicitly disconnected here or it keeps receiving edits meant for the new one */
	if(prev_model)
		disconnect(scene_info_wgt, nullptr, prev_model, nullptr);

	layers_cfg_wgt->setVisible(false);
	models_tbw->setVisible(models_tbw->count() > 0);

	action_design->setEnabled(models_tbw->count() > 0);
	action_magnifier->setChecked(false);

	if(models_tbw->count() > 0)
		action_design->activate(QAction::Trigger);
	else
		action_welcome->activate(QAction::Trigger);

	removeModelActions();

	edit_menu->clear();
	edit_menu->addAction(action_undo);
	edit_menu->addAction(action_redo);
	edit_menu->addSeparator();

	//Avoids the tree state saving in order to restore the current model tree state
	model_objs_wgt->saveTreeState(false);

	if(prev_model)
	{
		model_objs_wgt->saveTreeState(model_tree_states[prev_model],
																	model_tree_v_pos[prev_model]);
	}

	models_tbw->setCurrentIndex(model_nav_wgt->getCurrentIndex());
	arrange_menu.menuAction()->setEnabled(current_model != nullptr);

	QFile::remove(GlobalAttributes::getTemporaryFilePath(GlobalAttributes::LastModelFile));

	if(current_model)
	{
		/* Each time the current model is changed we have to change the last model link so the
		 * so the crash handler and bug report form can indentify the last modified model after
		 * their execution */
		#ifdef Q_OS_WIN
			// On Windows, since there's no symbolic links like Linux/macOs we forcibly create a copy of the current model as the last model
			QFile::copy(current_model->getTempFilename(), GlobalAttributes::getTemporaryFilePath(GlobalAttributes::LastModelFile));
		#else
			QFile::link(current_model->getTempFilename(), GlobalAttributes::getTemporaryFilePath(GlobalAttributes::LastModelFile));
		#endif

		QToolButton *tool_btn=nullptr;
		QList<QToolButton *> btns;
		QFont font;

		layers_cfg_wgt->setModel(current_model);
		current_model->setFocus(Qt::OtherFocusReason);
		current_model->cancelObjectAddition();
		tools_acts_tb->addSeparator();

		tools_acts_tb->addAction(current_model->action_new_object);
		tool_btn=qobject_cast<QToolButton *>(tools_acts_tb->widgetForAction(current_model->action_new_object));
		tool_btn->setPopupMode(QToolButton::InstantPopup);
		btns.push_back(tool_btn);

		tools_acts_tb->addAction(current_model->action_quick_actions);
		tool_btn=qobject_cast<QToolButton *>(tools_acts_tb->widgetForAction(current_model->action_quick_actions));
		tool_btn->setPopupMode(QToolButton::InstantPopup);
		btns.push_back(tool_btn);

		tools_acts_tb->addAction(current_model->action_edit);
		tool_btn=qobject_cast<QToolButton *>(tools_acts_tb->widgetForAction(current_model->action_edit));
		btns.push_back(tool_btn);

		tools_acts_tb->addAction(current_model->action_source_code);
		tool_btn=qobject_cast<QToolButton *>(tools_acts_tb->widgetForAction(current_model->action_source_code));
		btns.push_back(tool_btn);

		configureMoreActionsMenu();
		tools_acts_tb->addAction(more_actions_menu.menuAction());

		tool_btn = qobject_cast<QToolButton *>(tools_acts_tb->widgetForAction(more_actions_menu.menuAction()));
		tool_btn->setPopupMode(QToolButton::InstantPopup);
		btns.push_back(tool_btn);

		for(auto &btn : btns)
		{
			font = btn->font();
			font.setWeight(QFont::Medium);
			btn->setFont(font);
			GuiUtilsNs::configureWidgetFont(btn, GuiUtilsNs::MediumFontFactor);
		}

		edit_menu->addAction(current_model->action_copy);
		edit_menu->addAction(current_model->action_cut);
		edit_menu->addAction(current_model->action_duplicate);
		edit_menu->addAction(current_model->action_paste);
		edit_menu->addAction(current_model->action_remove);
		edit_menu->addAction(current_model->action_cascade_del);

		connect(current_model, &ModelWidget::s_modelModified, model_nav_wgt, &ModelNavigationWidget::setCurrentModelModified, Qt::UniqueConnection);

		connect(current_model, &ModelWidget::s_modelModified, this, [this](bool modified) {
			if(modified) updateToolsState();
		});

		connect(current_model, &ModelWidget::s_sceneDragDropped, this, &MainWindow::loadModelsFromMimeData, Qt::UniqueConnection);
		connect(current_model, &ModelWidget::s_manipulationCanceled, oper_list_wgt, &OperationListWidget::updateOperationList, Qt::UniqueConnection);
		connect(current_model, &ModelWidget::s_objectsMoved, oper_list_wgt, &OperationListWidget::updateOperationList, Qt::UniqueConnection);
		connect(current_model, &ModelWidget::s_objectModified,this, &MainWindow::updateDockWidgets, Qt::UniqueConnection);
		connect(current_model, &ModelWidget::s_objectCreated,this, &MainWindow::updateDockWidgets, Qt::UniqueConnection);
		connect(current_model, &ModelWidget::s_objectRemoved,this, &MainWindow::updateDockWidgets, Qt::UniqueConnection);
		connect(current_model, &ModelWidget::s_objectManipulated,this, &MainWindow::updateDockWidgets, Qt::UniqueConnection);
		connect(current_model, &ModelWidget::s_objectManipulated, this, &MainWindow::updateModelTabName, Qt::UniqueConnection);
		connect(current_model, &ModelWidget::s_objectModified, this, &MainWindow::updateModelTabName, Qt::UniqueConnection);

		connect(current_model, &ModelWidget::s_zoomModified, this, &MainWindow::__updateToolsState, Qt::UniqueConnection);
		connect(current_model, qOverload<BaseObjectView *>(&ModelWidget::s_sceneInteracted), this, &MainWindow::configureMoreActionsMenu, Qt::UniqueConnection);
		connect(current_model, qOverload<BaseObjectView *>(&ModelWidget::s_sceneInteracted), scene_info_wgt, &SceneInfoWidget::updateSelectedObject, Qt::UniqueConnection);
		connect(current_model, qOverload<int, const QRectF &>(&ModelWidget::s_sceneInteracted), scene_info_wgt, &SceneInfoWidget::updateSelectedObjects, Qt::UniqueConnection);
		connect(current_model, qOverload<const QPointF &>(&ModelWidget::s_sceneInteracted), scene_info_wgt, &SceneInfoWidget::updateMousePosition, Qt::UniqueConnection);
		connect(current_model, &ModelWidget::s_zoomModified, scene_info_wgt, &SceneInfoWidget::updateSceneZoom, Qt::UniqueConnection);

		/* Qt::UniqueConnection doesn't support lambda slots (only plain member-function pointers) --
		 * asserts at runtime if passed one. Matches the existing s_modelModified lambda connection
		 * below/elsewhere in this method, which is also deliberately left without it */
		connect(current_model, &ModelWidget::s_scenesListChanged, this, [this](){
			scene_info_wgt->updateScenesCombo(current_model->getSceneNames(), current_model->getActiveSceneIndex());
		});

		connect(current_model, &ModelWidget::s_activeSceneChanged, this, [this](int idx){
			scene_info_wgt->updateScenesCombo(current_model->getSceneNames(), idx);
		});

		connect(current_model, &ModelWidget::s_modelSaveReloadRequested, this, [this]() {
			saveModel(current_model);

			if(model_valid_wgt->hasValidationErrors())
				Messagebox::alert(tr("Could not reload the model because the validation process found errors that must be resolved."));
			else
				__trycatch( reloadModel(current_model->getFilename(), models_tbw->currentIndex()); )
		});

		connect(scene_info_wgt, &SceneInfoWidget::s_activeSceneSelected, current_model, &ModelWidget::setActiveScene, Qt::UniqueConnection);
		connect(scene_info_wgt, &SceneInfoWidget::s_segmentationModeSelected, current_model, &ModelWidget::setPendingSegmentationMode, Qt::UniqueConnection);
		connect(scene_info_wgt, &SceneInfoWidget::s_thresholdSelected, current_model, &ModelWidget::setPendingSceneThreshold, Qt::UniqueConnection);
		connect(scene_info_wgt, &SceneInfoWidget::s_hideRelationshipsToggled, current_model, &ModelWidget::setPendingHideRelationships, Qt::UniqueConnection);

		connect(current_model, &ModelWidget::s_newLayerRequested, this, &MainWindow::addNewLayer);
		connect(current_model, &ModelWidget::s_objectsLayerChanged, layers_cfg_wgt, &LayersConfigWidget::updateRelsVisibility);

		connect(current_model, &ModelWidget::s_zoomModified, this, [this](double zoom) {
			ObjectsScene::setLockDelimiterScale(action_lock_delim->isChecked(), zoom);
			current_model->update();
		});

		connect(action_align_grid, &QAction::triggered, this, &MainWindow::setGridOptions, Qt::UniqueConnection);
		connect(action_show_grid, &QAction::triggered, this, &MainWindow::setGridOptions, Qt::UniqueConnection);
		connect(action_show_delimiters, &QAction::triggered, this, &MainWindow::setGridOptions, Qt::UniqueConnection);
		connect(action_lock_delim, &QAction::triggered, this, &MainWindow::setGridOptions, Qt::UniqueConnection);

		connect(action_magnifier, &QAction::toggled, current_model, &ModelWidget::showMagnifierArea, Qt::UniqueConnection);
		connect(action_overview, &QAction::toggled, this, &MainWindow::showOverview, Qt::UniqueConnection);
		connect(overview_wgt, &ModelOverviewWidget::s_overviewVisible, action_overview, &QAction::setChecked, Qt::UniqueConnection);\

		connect(current_model, &ModelWidget::s_maginifierAreaVisible, this, [this](bool show) {
			action_magnifier->blockSignals(true);
			action_magnifier->setChecked(show);
			action_magnifier->blockSignals(false);
		});

		if(action_overview->isChecked())
			overview_wgt->show(current_model);

		scene_info_wgt->updateMousePosition(QPointF(0,0));
		scene_info_wgt->updateSceneZoom(current_model->getCurrentZoom());
		scene_info_wgt->updateScenesCombo(current_model->getSceneNames(), current_model->getActiveSceneIndex());
		scene_info_wgt->updateSegmentationInfo(current_model->getDatabaseModel()->getSavedSegmentationMode(),
																						current_model->getDatabaseModel()->getSavedSegThreshold());
		scene_info_wgt->updateHideRelationships(current_model->getDatabaseModel()->isSavedHideRelationships());
		current_model->emitSceneInteracted();

		ObjectsScene::setLockDelimiterScale(action_lock_delim->isChecked(),
																				current_model->getCurrentZoom());
		current_model->update();
	}

	updateWindowTitle();

	edit_menu->addSeparator();
	edit_menu->addAction(action_configure);

	updateToolsState();

	oper_list_wgt->setModel(current_model);
	model_objs_wgt->setModel(current_model);
	model_valid_wgt->setModel(current_model);
	obj_finder_wgt->setModel(current_model);
	changelog_wgt->setModel(current_model);

	if(current_model)
	{
		model_objs_wgt->restoreTreeState(model_tree_states[current_model],
																		 model_tree_v_pos[current_model]);
	}

	model_objs_wgt->saveTreeState(true);

	emit s_currentModelChanged(current_model);
}

void MainWindow::setGridOptions()
{
	GeneralConfigWidget *conf_wgt = configuration_wgt->getConfigurationWidget<GeneralConfigWidget>();
	std::map<QString, attribs_map> attribs = conf_wgt->getConfigurationParams();

	ObjectsScene::setShowGrid(action_show_grid->isChecked());
	ObjectsScene::setShowPageDelimiters(action_show_delimiters->isChecked());
	ObjectsScene::setAlignObjectsToGrid(action_align_grid->isChecked());
	ObjectsScene::setLockDelimiterScale(action_lock_delim->isChecked(),
																			current_model ? current_model->getCurrentZoom() : 1);

	if(current_model)
	{
		//Align the object to grid is the option is checked
		if(action_align_grid->isChecked())
		{
			current_model->alignObjectsToGrid();

			//Forcing the relationship updating to fit the new position of the tables
			current_model->getDatabaseModel()->setObjectsModified({ ObjectType::Relationship, ObjectType::BaseRelationship });
		}

		//Redraw the scene to apply the new grid options
		current_model->update();
	}

	attribs[Attributes::Configuration][Attributes::ShowCanvasGrid] = action_show_grid->isChecked() ? Attributes::True : Attributes::False;
	attribs[Attributes::Configuration][Attributes::ShowPageDelimiters] = action_show_delimiters->isChecked() ? Attributes::True : Attributes::False;
	attribs[Attributes::Configuration][Attributes::AlignObjsToGrid] = action_align_grid->isChecked() ? Attributes::True : Attributes::False;
	attribs[Attributes::Configuration][Attributes::LockPageDelimResize] = action_lock_delim->isChecked() ? Attributes::True : Attributes::False;

	conf_wgt->setConfigurationSection(Attributes::Configuration, attribs[Attributes::Configuration]);
}

void MainWindow::applyZoom()
{
	if(current_model)
	{
		double zoom = current_model->getCurrentZoom();

		if(sender() == action_normal_zoom)
			zoom = 1;
		else if(sender() == action_inc_zoom && zoom < ModelWidget::MaximumZoom)
			zoom += ModelWidget::ZoomIncrement;
		else if(sender() == action_dec_zoom && zoom > ModelWidget::MinimumZoom)
			zoom -= ModelWidget::ZoomIncrement;

		current_model->applyZoom(zoom);
		updateToolsState();
	}
}

void MainWindow::removeModelActions()
{
	QList<QAction *> act_list = tools_acts_tb->actions();

	while(act_list.size() > ToolsActionsCount)
	{
		tools_acts_tb->removeAction(act_list.back());
		act_list.pop_back();
	}
}

void MainWindow::adjustToolsButtonsWidth()
{
	QList<QToolButton *> btns;
	QToolButton *btn = nullptr;
	int max_w = 0;

	for(auto &act : tools_acts_tb->actions())
	{
		btn = qobject_cast<QToolButton *>(tools_acts_tb->widgetForAction(act));

		if(!btn || !act->isVisible())
			continue;

		btns.append(btn);
		max_w = qMax(max_w, btn->sizeHint().width());
	}

	/* Forcing all the buttons in the tools toolbar to have
	 * the same width as the widest one */
	for(auto &tool_btn : btns)
		tool_btn->setMinimumWidth(max_w);
}

bool MainWindow::closeModel(int model_id, bool confirm)
{
	QWidget *tab = nullptr;

	if(model_id >= 0)
		tab = models_tbw->widget(model_id);
	else
	{
		tab = models_tbw->currentWidget();
		model_id = models_tbw->currentIndex();
	}

	if(!tab)
		return false;

	ModelWidget *model = dynamic_cast<ModelWidget *>(tab);

	// Avoid closing the model if it has interaction disabled
	if(!model->isInteractive())
		return false;

	overview_wgt->close();

	int msg_res = QDialog::Accepted;
	bool model_closed = false;

	//Ask the user to save the model if its modified
	if(confirm && model->isModified())
	{
		msg_res = Messagebox::confirm(tr("Save model"),
																	tr("The model <strong>%1</strong> was modified! Do you really want to close without saving it?")
																	.arg(model->getDatabaseModel()->getName()),
																	Messagebox::YesNoButtons);

		if(msg_res == Messagebox::Rejected)
			return false;
	}

	if(!model->isModified() ||
		 (model->isModified() && msg_res == Messagebox::Accepted))
	{
		model_nav_wgt->removeModel(model_id);
		model_tree_states.remove(model);
		model_tree_v_pos.remove(model);

		model->blockSignals(true);
		model->setModified(false);

		//Remove the temporary file related to the closed model
		QDir arq_tmp;
		arq_tmp.remove(model->getTempFilename());

		//Removing model specific actions from general toolbar
		removeModelActions();
		models_tbw->removeTab(model_id);
		model_closed = true;
	}

	if(models_tbw->count() > 0)
		setCurrentModel();
	else
	{
		current_model = nullptr;
		setCurrentModel();
		stopSaveTimers(true);
		models_tbw->setVisible(false);
	}

	delete model;
	emit s_modelClosed();

	return model_closed;
}

void MainWindow::reloadModel(const QString &filename, int model_idx)
{
	try
	{
		if(model_idx < 0)
			return;

		if(!closeModel(model_idx))
			return;

		if(!filename.endsWith(GlobalAttributes::DbModelExt))
			emit s_modelLoadRequested(filename, model_idx);
		else
			addModel(filename, model_idx);
	}
	catch(Exception &e)
	{
		models_tbw->removeTab(model_idx);
		model_nav_wgt->removeModel(model_idx);
		setCurrentModel();
		throw Exception(e, PGM_FUNC, PGM_FILE, PGM_LINE);
	}
}

void MainWindow::updateModelTabName()
{
	if(current_model && current_model->db_model->getName() != models_tbw->tabText(models_tbw->currentIndex()))
		model_nav_wgt->updateModelText(models_tbw->currentIndex(), current_model->db_model->getName(), current_model->getFilename());
}

void MainWindow::updateWindowTitle()
{
	if(!current_model || current_model->getFilename().isEmpty())
		setWindowTitle(window_title);
	else
		setWindowTitle(window_title + " - " + QDir::toNativeSeparators(current_model->getFilename()));
}

void MainWindow::applyConfigurations()
{
	GeneralConfigWidget *conf_wgt =
			configuration_wgt->getConfigurationWidget<GeneralConfigWidget>();

	scene_info_wgt->obj_sel_info_frm->setHidden(conf_wgt->hide_obj_sel_info_chk->isChecked());
	scene_info_wgt->cursor_pos_info_frm->setHidden(conf_wgt->hide_cur_pos_zoom_info_chk->isChecked());

	//Disable the auto save if the option is not checked
	if(!conf_wgt->autosave_interv_chk->isChecked())
	{
		//Stop the save timer
		model_save_timer.setInterval(InfinityInterval);
		model_save_timer.stop();
	}
	else
	{
		model_save_timer.setInterval(conf_wgt->autosave_interv_spb->value() * 60000);
		model_save_timer.start();
	}

	//Temporary models are saved every five minutes
	tmpmodel_save_timer.setInterval(model_save_timer.interval() < InfinityInterval ? model_save_timer.interval()/2 : 300000);
	tmpmodel_save_timer.start();

	qApp->setOverrideCursor(Qt::WaitCursor);

	/* The hash codes of the tables, which the relationships use to skip the reconfiguration
	 * of their lines, don't change with the line style or width, so we force the reconfiguration */
	bool line_style_changed =
			configuration_wgt->getConfigurationWidget<RelationshipConfigWidget>()->isLineStyleChanged() ||
			configuration_wgt->getConfigurationWidget<AppearanceConfigWidget>()->isRelBorderWidthChanged();

	//Force the update of all opened models
	for(auto &model : models_tbw->findChildren<ModelWidget *>())
	{
		model->updateObjectsOpacity();
		model->db_model->setObjectsModified();
		model->db_model->setCodesInvalidated();

		if(line_style_changed)
		{
			for(auto &scene : model->getScenes())
				scene->invalidateRelationshipsRoutes(true);
		}
	}

	if(current_model)
		setGridOptions();

	updateConnections(true);
	qApp->restoreOverrideCursor();
}

void MainWindow::saveAllModels()
{
	try
	{
		if(models_tbw->count() > 0 &&
				((sender()==action_save_all) ||
				 (sender()==&model_save_timer &&	this->isActiveWindow())))

		{
			for(auto i = 0; i < models_tbw->count(); i++)
				this->saveModel(dynamic_cast<ModelWidget *>(models_tbw->widget(i)));
		}
	}
	catch(Exception &e)
	{
		Messagebox::error(e, PGM_FUNC, PGM_FILE, PGM_LINE);
	}
}

void MainWindow::saveModel(ModelWidget *model)
{
	try
	{
		if(!model)
			model = current_model;

		if(model)
		{
			Messagebox msg_box;
			DatabaseModel *db_model=model->getDatabaseModel();

			if(confirm_validation && db_model->isInvalidated())
			{
				msg_box.show(tr("Confirmation"),
										 tr(" <strong>WARNING:</strong> The model <strong>%1</strong> has not been validated since the last modification! It's recommended to validate it before save in order to create a consistent model otherwise the generated file will be broken demanding manual fixes to be loadable again!").arg(db_model->getName()),
										 Messagebox::Alert, Messagebox::AllButtons,
										 tr("Validate"), tr("Save anyway"), "",
										 GuiUtilsNs::getIconPath("validation"), GuiUtilsNs::getIconPath("save"));

				//If the user cancel the saving force the stopping of autosave timer to give user the chance to validate the model
				if(msg_box.isCanceled())
				{
					model_save_timer.stop();

					//The autosave timer will be reactivated in 5 minutes
					QTimer::singleShot(300000, &model_save_timer, qOverload<>(&QTimer::start));
				}
				else if(msg_box.isAccepted())
				{
					validation_btn->setChecked(true);
					this->pending_op=(sender()==action_save_as ? PendingSaveAsOp : PendingSaveOp);
					action_design->setChecked(true);
					model_valid_wgt->validateModel();
				}
			}

			stopSaveTimers(true);

			if((!confirm_validation ||
					(!db_model->isInvalidated() ||
					 (confirm_validation && db_model->isInvalidated() && !msg_box.isCanceled() && msg_box.isRejected())))
				 && (model->isModified() || sender()==action_save_as))
			{
				//If the action that calls the slot were the 'save as' or the model filename isn't set
				if(sender()==action_save_as || model->filename.isEmpty() || pending_op==PendingSaveAsOp)
				{
					QStringList sel_files = GuiUtilsNs::selectFiles(
																		tr("Save '%1' as...").arg(model->db_model->getName()),
																		QFileDialog::AnyFile,	QFileDialog::AcceptSave,
																		{ tr("Database model (*%1)").arg(GlobalAttributes::DbModelExt) },
																		{},	GlobalAttributes::DbModelExt);

					if(!sel_files.isEmpty())
					{
						model->saveModel(sel_files.at(0));
						registerRecentModel(sel_files.at(0));
						model_nav_wgt->updateModelText(models_tbw->indexOf(model),
																					 model->getDatabaseModel()->getName(), sel_files.at(0));
						emit s_modelSaved(model);
					}
				}
				else
				{
					bool save_model = true;
					ModelWidget *aux_model = nullptr;

					/* We check if the model being save is loaded in other tab(s). If so, we raise a warning message related to the
					 * risk of overwriting and possible data/work loss if the model being saved is an older version */
					for(int idx = 0; idx < models_tbw->count(); idx++)
					{
						aux_model = dynamic_cast<ModelWidget *>(models_tbw->widget(idx));

						if(model != aux_model && model->getFilename() == aux_model->getFilename())
						{
							msg_box.show(tr("<strong>WARNING:</strong> the database model <strong>%1</strong>, file <strong>%2</strong>, is also loaded in another tab! Saving the current model to the file may lead to data loss if its version in memory is outdated compared to what is loaded in the other tab. Do you really want to proceed with the saving?")
													 .arg(model->getDatabaseModel()->getName(), model->getFilename()),
													 Messagebox::Alert, Messagebox::YesNoButtons);

							save_model = msg_box.isAccepted();
							break;
						}
					}

					if(save_model)
					{
						model->saveModel();
						emit s_modelSaved(model);
					}
				}

				updateWindowTitle();
				model_valid_wgt->clearOutput();
			}

			stopSaveTimers(false);
			action_save_model->setEnabled(model->isModified());
		}
	}
	catch(Exception &e)
	{
		stopSaveTimers(false);
		throw Exception(e.getErrorMessage(),e.getErrorCode(),PGM_FUNC,PGM_FILE,PGM_LINE, &e);
	}
}

void MainWindow::validateBeforeOperation()
{
	if(!current_model ||
		 (curr_view != ExportView && curr_view != DiffView) ||
		 pending_op != NoPendingOp)
		return;

	DatabaseModel *db_model = current_model->getDatabaseModel();

	if(confirm_validation && db_model->isInvalidated())
	{
		Messagebox msgbox;
		bool is_export = (curr_view == ExportView);
		QString btn_lbl = is_export ? tr("Export anyway") : tr("Diff anyway"),
				icon_pth = GuiUtilsNs::getIconPath(is_export ? "export" : "diff");

		msgbox.show(tr("Confirmation"), tr("<strong>WARNING:</strong> The model <strong>%1</strong> has not been validated since the last modification! Before running the selected operation it's recommended to validate in order to correctly create the objects on database server!").arg(db_model->getName()),
								Messagebox::Alert, Messagebox::YesNoButtons, tr("Validate"), btn_lbl, "",
								GuiUtilsNs::getIconPath("validation"), icon_pth);

		if(msgbox.isAccepted())
		{
			pending_op = is_export ? PendingExportOp : PendingDiffOp;
			changeCurrentView(DesignView);
			validation_btn->setChecked(true);
			model_valid_wgt->validateModel();
		}
	}
}

void MainWindow::printModel()
{
	if(current_model)
	{
		QPrintDialog print_dlg;
		QPrinter *printer=nullptr;
		QPageLayout curr_page_lt, orig_page_lt, base_page_lt;
		QPrinter::OutputFormat orig_format;
		QString orig_printer_name;
		GeneralConfigWidget *conf_wgt = configuration_wgt->getConfigurationWidget<GeneralConfigWidget>();

		print_dlg.setOption(QAbstractPrintDialog::PrintCurrentPage, false);
		print_dlg.setWindowTitle(tr("Database model printing"));

		//Get the current page configuration of the scene
		orig_page_lt = ObjectsScene::getPageLayout();

		//Get a reference to the printer
		printer = print_dlg.printer();

		/* Sets the printer options based upon the configurations from the scene. The printer can refuse part
		 * of the layout (e.g. margins smaller than its hardware minimum), so the layout it actually holds is
		 * the reference used to detect changes made by the user in the dialog */
		printer->setPageLayout(orig_page_lt);
		base_page_lt = printer->pageLayout();
		orig_format = printer->outputFormat();
		orig_printer_name = printer->printerName();

		//Allows the user to print only a range of the model's pages
		unsigned page_cnt = current_model->getPrintPageCount(base_page_lt, action_lock_delim->isChecked());

		if(page_cnt > 0)
		{
			print_dlg.setOption(QAbstractPrintDialog::PrintPageRange, true);
			print_dlg.setMinMax(1, page_cnt);
			print_dlg.setFromTo(1, page_cnt);
		}

		print_dlg.exec();

		//If the user confirms the printing
		if(print_dlg.result() == QDialog::Accepted)
		{
			Messagebox msg_box;

			/* When the destination is changed in the dialog (e.g. to PDF) Qt matches the paper against the sizes of the
			 * new destination and may replace it (e.g. A4 -> Letter) even though the user didn't touch the paper settings.
			 * In this case the scene's layout is applied again to the new destination */
			if(printer->outputFormat() != orig_format || printer->printerName() != orig_printer_name)
			{
				printer->setPageLayout(orig_page_lt);
				base_page_lt = printer->pageLayout();
			}

			// Checking If the user modified the default settings on the printer overriding the scene configurations
			curr_page_lt = printer->pageLayout();

			if(base_page_lt.marginsPoints() != curr_page_lt.marginsPoints() ||
				 base_page_lt.pageSize().id() != curr_page_lt.pageSize().id() ||
				 base_page_lt.pageSize().rectPoints() != curr_page_lt.pageSize().rectPoints())
			{
				msg_box.show("", tr("Changes were detected in the definitions of paper/margin which may cause the incorrect printing of the objects. Which configurations do you want to use?"),
										 Messagebox::Alert, Messagebox::AllButtons,
										 tr("New settings"), tr("Defaults"), tr("Cancel"),
										 GuiUtilsNs::getIconPath("new"),
										 GuiUtilsNs::getIconPath("defaults"));
			}

			if(!msg_box.isCanceled())
			{
				if(msg_box.isRejected())
				{
					// Retore the page configuration to the scene's default (as accepted by the printer)
					printer->setPageLayout(base_page_lt);
				}

				current_model->printModel(printer,
																	conf_wgt->print_grid_chk->isChecked(),
																	conf_wgt->print_pg_num_chk->isChecked(),
																	action_lock_delim->isChecked());
			}
		}
	}
}

void MainWindow::loadModel()
{
	try
	{
		QStringList sel_files = GuiUtilsNs::selectFiles(
															tr("Load model"),
															QFileDialog::ExistingFiles,	QFileDialog::AcceptOpen,
															{ tr("Database model (*%1)").arg(GlobalAttributes::DbModelExt),
																tr("All files (*.*)") }, {},
															GlobalAttributes::DbModelExt);

		if(!sel_files.isEmpty())
			loadModels(sel_files);
	}
	catch(Exception &e)
	{
		Messagebox::error(e, PGM_FUNC, PGM_FILE, PGM_LINE);
	}
}

void MainWindow::loadModel(const QString &filename)
{
	loadModels({ filename });
}

void MainWindow::loadModels(const QStringList &files)
{
	if(files.isEmpty())
		return;

	int i = -1;
	QStringList loaded_files;

	try
	{
		qApp->setOverrideCursor(Qt::WaitCursor);

		for(auto &file : files)
		{
			i++;

			if(!file.endsWith(GlobalAttributes::DbModelExt))
			{
				emit s_modelLoadRequested(file);
				continue;
			}

			addModel(file);
			loaded_files.append(file);
		}

		registerRecentModels(loaded_files);
		qApp->restoreOverrideCursor();
	}
	catch(Exception &e)
	{
		registerRecentModels(loaded_files);

		if(files[i].endsWith(GlobalAttributes::DbModelExt))
			showFixMessage(e, files[i]);
		//A user-initiated cancellation isn't an error -- see DatabaseModel::loadModel()
		else if(e.getErrorCode() != ErrorCode::OperationCancelled)
		{
			Messagebox::error(e, PGM_FUNC, PGM_FILE, PGM_LINE);
		}
	}
}

void MainWindow::showFixMessage(Exception &e, const QString &filename)
{
	//A cancelled load isn't a broken file -- nothing to offer fixing here
	if(e.getErrorCode() == ErrorCode::OperationCancelled)
		return;

	Messagebox msg_box;

	msg_box.show(Exception(Exception::getErrorMessage(ErrorCode::ModelFileNotLoaded).arg(filename),
												 ErrorCode::ModelFileNotLoaded ,PGM_FUNC,PGM_FILE,PGM_LINE, &e),
							 tr("Could not load the database model file `%1'! Check the error stack to see details. You can try to fix it in order to make it loadable again.").arg(filename),
							 Messagebox::Error, Messagebox::YesNoButtons,
							 tr("Fix model"), tr("Cancel"), "",
							 GuiUtilsNs::getIconPath("fixobject"), GuiUtilsNs::getIconPath("cancel"));

	if(msg_box.isAccepted())
	{
		ModelFixWidget *model_fix_wgt = fix_tools_wgt->findChild<ModelFixWidget *>();
		model_fix_wgt->setInputModel(filename, true);
		fix_tools_wgt->tools_tbw->setCurrentIndex(0);
		action_fix->setChecked(true);
	}
}

void MainWindow::setConfirmValidation(bool value)
{
	confirm_validation=value;
}

ModelWidget *MainWindow::getCurrentModel()
{
	return current_model;
}

void MainWindow::__updateToolsState()
{
	updateToolsState(false);
}

void MainWindow::updateToolsState(bool model_closed)
{
	bool enabled=(!model_closed && current_model);

	action_print->setEnabled(enabled);
	action_save_as->setEnabled(enabled);
	action_save_model->setEnabled(enabled && current_model->isModified());
	action_save_all->setEnabled(enabled);
	action_export->setEnabled(enabled);
	action_close_model->setEnabled(enabled);
	action_show_grid->setEnabled(enabled);
	action_show_delimiters->setEnabled(enabled);
	action_lock_delim->setEnabled(enabled);
	action_overview->setEnabled(enabled);

	action_normal_zoom->setEnabled(enabled);
	action_inc_zoom->setEnabled(enabled && current_model->getCurrentZoom() < ModelWidget::MaximumZoom);
	action_dec_zoom->setEnabled(enabled && current_model->getCurrentZoom() > ModelWidget::MinimumZoom);
	action_normal_zoom->setEnabled(enabled && (current_model->getCurrentZoom() * 100) != 100);
	action_align_grid->setEnabled(enabled);
	action_undo->setEnabled(enabled);
	action_redo->setEnabled(enabled);
	action_compact_view->setEnabled(enabled);
	action_magnifier->setEnabled(enabled && current_model->getCurrentZoom() < 1);
	action_expand_canvas->setEnabled(enabled);

	if(!model_closed && current_model && models_tbw->count() > 0)
	{
		action_undo->setEnabled(current_model->op_list->isUndoAvailable());
		action_redo->setEnabled(current_model->op_list->isRedoAvailable());
	}
}

void MainWindow::updateDockWidgets()
{
	qApp->setOverrideCursor(Qt::WaitCursor);

	oper_list_wgt->updateOperationList();
	model_objs_wgt->updateObjectsView();

	/* Any operation executed over the model will reset the validation and
	the finder will execute the search again */
	model_valid_wgt->setModel(current_model);

	if(current_model &&
			obj_finder_wgt->result_view->model() &&
			obj_finder_wgt->result_view->model()->rowCount() > 0)
		obj_finder_wgt->findObjects();

	qApp->restoreOverrideCursor();
}

void MainWindow::showOverview(bool show)
{
	if(show && current_model && !overview_wgt->isVisible())
		overview_wgt->show(current_model);
	else if(!show)
		overview_wgt->close();
}

void MainWindow::openSupport()
{
	QDesktopServices::openUrl(QUrl(GlobalAttributes::PgModelerSupport));
}

void MainWindow::toggleUpdateNotifier(bool show)
{
#ifndef NO_UPDATE_CHECK
	if(show)
	{
		setFloatingWidgetPos(update_notifier_wgt,  qobject_cast<QAction *>(sender()), model_acts_tb, false);
		action_about->setChecked(false);
		action_donate->setChecked(false);
	}

	update_notifier_wgt->adjustSize();
	update_notifier_wgt->setVisible(show);
#endif
}

void MainWindow::toggleAboutWidget(bool show)
{
	if(show)
	{
		setFloatingWidgetPos(about_wgt, qobject_cast<QAction *>(sender()), model_acts_tb, false);
		action_update_found->setChecked(false);
		action_donate->setChecked(false);
	}

	about_wgt->adjustSize();
	about_wgt->setVisible(show);
}

void MainWindow::toggleDonateWidget(bool show)
{
	if(show)
	{
		setFloatingWidgetPos(donate_wgt, qobject_cast<QAction *>(sender()), model_acts_tb, false);
		action_about->setChecked(false);
		action_update_found->setChecked(false);
	}

	donate_wgt->adjustSize();
	donate_wgt->setVisible(show);
}

void MainWindow::setFloatingWidgetPos(QWidget *widget, QAction *act, QToolBar *toolbar, bool map_to_window)
{
	if(!widget || !act  || !toolbar)
		return;

	QWidget *wgt=toolbar->widgetForAction(act);
	QPoint pos_orig=(wgt ? wgt->pos() : QPoint(0,0)), pos;

	if(map_to_window)
		pos = wgt->mapTo(this, pos);

	pos.setX(pos_orig.x() - 10);
	pos.setY(toolbar->pos().y() + toolbar->height() /* - 10 */);

	if((pos.x() + widget->width()) > this->width())
		pos.setX(pos_orig.x() - (widget->width() - 40));

	widget->move(pos);
}

void MainWindow::setBottomFloatingWidgetPos(QWidget *widget, QAbstractButton *btn)
{
	if(!widget || !btn)
		return;

	QPoint btn_parent_pos = mapTo(this, tool_btns_bar_wgt->pos()),
			btn_pos = mapTo(this, btn->pos());

	int py = btn_parent_pos.y() - (widget->height() - btn->height() - (2 * v_splitter1->handleWidth())) + 1;

	if(main_menu_mb->isVisible())
		py += main_menu_mb->height();

	widget->move(btn_pos.x() + tools_acts_tb->width() + 1, py);
}

void MainWindow::configureSamplesMenu()
{
	QDir dir(GlobalAttributes::getSamplesPath());
	QStringList files = dir.entryList({ QString("*%1").arg(GlobalAttributes::DbModelExt) });
	QAction *act  =nullptr;
	QString path;

	while(!files.isEmpty())
	{
		act = sample_mdls_menu.addAction(files.front(), this, &MainWindow::loadModelFromAction);
		path = QFileInfo(GlobalAttributes::getSamplesPath() + GlobalAttributes::DirSeparator + files.front()).absoluteFilePath();
		act->setToolTip(path);
		act->setData(path);
		act->setIcon(GuiUtilsNs::getIcon("dbmfile"));
		files.pop_front();
	}

	if(sample_mdls_menu.isEmpty())
	{
		act = sample_mdls_menu.addAction(tr("(no samples found)"));
		act->setEnabled(false);
	}

	sample_mdls_menu.setToolTipsVisible(true);
	welcome_wgt->sample_tb->setMenu(&sample_mdls_menu);
}

void MainWindow::storeDockWidgetsSettings()
{
	GeneralConfigWidget *conf_wgt = configuration_wgt->getConfigurationWidget<GeneralConfigWidget>();
	attribs_map params;

	params[Attributes::Validator]=Attributes::True;
	params[Attributes::SqlValidation]=(model_valid_wgt->sql_validation_chk->isChecked() ? Attributes::True : "");
	params[Attributes::UseUniqueNames]=(model_valid_wgt->use_tmp_names_chk->isChecked() ? Attributes::True : "");
	params[Attributes::Version]=model_valid_wgt->version_cmb->currentText();
	conf_wgt->setConfigurationSection(Attributes::Validator, params);
	params.clear();

	params[Attributes::ObjectFinder]=Attributes::True;
	params[Attributes::SelectObjects]=(obj_finder_wgt->select_btn->isChecked() ? Attributes::True : "");
	params[Attributes::FadeInObjects]=(obj_finder_wgt->fade_btn->isChecked() ? Attributes::True : "");
	params[Attributes::RegularExp]=(obj_finder_wgt->regexp_chk->isChecked() ? Attributes::True : "");
	params[Attributes::CaseSensitive]=(obj_finder_wgt->case_sensitive_chk->isChecked() ? Attributes::True : "");
	params[Attributes::ExactMatch]=(obj_finder_wgt->exact_match_chk->isChecked() ? Attributes::True : "");
	conf_wgt->setConfigurationSection(Attributes::ObjectFinder, params);
	params.clear();

	params[Attributes::LayersConfig] = Attributes::True;
	params[Attributes::RelsFollowTabsVisibility] = layers_cfg_wgt->rels_tabs_visibility_chk->isChecked() ? Attributes::True : "";
	params[Attributes::SelObjsInLayers] = layers_cfg_wgt->sel_objects_chk->isChecked() ? Attributes::True : "";
	conf_wgt->setConfigurationSection(Attributes::LayersConfig, params);
	params.clear();
}

void MainWindow::restoreDockWidgetsSettings()
{
	GeneralConfigWidget *conf_wgt = configuration_wgt->getConfigurationWidget<GeneralConfigWidget>();
	std::map<QString, attribs_map> confs=conf_wgt->getConfigurationParams();

	if(confs.count(Attributes::Validator))
	{
		model_valid_wgt->sql_validation_chk->setChecked(confs[Attributes::Validator][Attributes::SqlValidation]==Attributes::True);
		model_valid_wgt->use_tmp_names_chk->setChecked(confs[Attributes::Validator][Attributes::UseUniqueNames]==Attributes::True);
		model_valid_wgt->version_cmb->setCurrentText(confs[Attributes::Validator][Attributes::Version]);
	}

	if(confs.count(Attributes::ObjectFinder))
	{
		obj_finder_wgt->select_btn->setChecked(confs[Attributes::ObjectFinder][Attributes::SelectObjects]==Attributes::True);
		obj_finder_wgt->fade_btn->setChecked(confs[Attributes::ObjectFinder][Attributes::FadeInObjects]==Attributes::True);
		obj_finder_wgt->regexp_chk->setChecked(confs[Attributes::ObjectFinder][Attributes::RegularExp]==Attributes::True);
		obj_finder_wgt->case_sensitive_chk->setChecked(confs[Attributes::ObjectFinder][Attributes::CaseSensitive]==Attributes::True);
		obj_finder_wgt->exact_match_chk->setChecked(confs[Attributes::ObjectFinder][Attributes::ExactMatch]==Attributes::True);
	}

	if(confs.count(Attributes::LayersConfig))
	{
		layers_cfg_wgt->rels_tabs_visibility_chk->setChecked(confs[Attributes::LayersConfig][Attributes::RelsFollowTabsVisibility]==Attributes::True);
		layers_cfg_wgt->sel_objects_chk->setChecked(confs[Attributes::LayersConfig][Attributes::SelObjsInLayers]==Attributes::True);
	}
}

void MainWindow::executePendingOperation(bool valid_error)
{
	if(valid_error || pending_op == NoPendingOp)
		return;

	static const QString op_names[] { "", QT_TR_NOOP("save"), QT_TR_NOOP("save"),
																		QT_TR_NOOP("export"), QT_TR_NOOP("diff") };

	static const QIcon op_icons[] { QIcon(), GuiUtilsNs::getIcon("save"), GuiUtilsNs::getIcon("saveas"),
									 GuiUtilsNs::getIcon("export"), GuiUtilsNs::getIcon("diff") };

	GuiUtilsNs::createOutputTreeItem(model_valid_wgt->output_trw,
																	 tr("Executing pending <strong>%1</strong> operation...").arg(tr(op_names[pending_op].toUtf8().constData())),
																	 op_icons[pending_op]);

	if(pending_op == PendingSaveOp || pending_op == PendingSaveAsOp)
		saveModel();
	else if(pending_op == PendingExportOp)
		changeCurrentView(ExportView);
	else if(pending_op == PendingDiffOp)
		changeCurrentView(DiffView);

	pending_op = NoPendingOp;
}

void MainWindow::changeCurrentView(MWViewsId view_id)
{
	if(view_id == curr_view)
		return;

	layers_cfg_wgt->setVisible(false);
	changelog_wgt->setVisible(false);

	bool enable = (view_id == DesignView);
	QList<QAction *> actions;

	curr_view = view_id;

	for(auto [vw_id, vw_act] : view_actions.asKeyValueRange())
	{
		vw_act->blockSignals(true);
		vw_act->setChecked(false);

		if(view_id == vw_id && !vw_act->isChecked())
		{
			vw_act->setChecked(true);
			views_stw->setCurrentIndex(view_id);
		}

		vw_act->blockSignals(false);
	}

	actions = tools_acts_tb->actions();
	for(int i = ToolsActionsCount; i < actions.count(); i++)
		actions[i]->setVisible(enable && current_model && current_model->isInteractive());

	if(!enable)
		overview_wgt->close();

	actions = edit_menu->actions();
	actions.removeOne(action_configure);

	for(auto &act : actions)
		act->setEnabled(enable);

	actions = canvas_menu->actions();
	for(auto &act : actions)
		act->setEnabled(enable);

	model_nav_wgt->setEnabled(enable);
	action_print->setEnabled(enable);
	action_close_model->setEnabled(enable);
	action_save_as->setEnabled(enable);
	about_wgt->hide();
	donate_wgt->hide();
}

void MainWindow::changeCurrentView(bool checked)
{
	QAction *curr_act = qobject_cast<QAction *>(sender());
	MWViewsId view_id = static_cast<MWViewsId>(curr_act->data().toInt());

	/* If the user let uncommited configuration changes
	 * we don't change the view and keep the configuration view open */
	if(checked && configuration_wgt->checkChangedConfiguration() == Messagebox::Canceled)
	{
		curr_act->blockSignals(true);
		curr_act->setChecked(false);
		curr_act->blockSignals(false);
		return;
	}

	layers_cfg_wgt->setVisible(false);
	changelog_wgt->setVisible(false);

	if(checked)
	{
		changeCurrentView(view_id);

		if(view_id == ExportView || view_id == DiffView)
			validateBeforeOperation();
	}
	else
	{
		curr_act->blockSignals(true);
		curr_act->setChecked(true);
		curr_act->blockSignals(false);
	}
}

void MainWindow::reportBug()
{
	BugReportForm bugrep_frm;
	GuiUtilsNs::resizeWidget(&bugrep_frm);
	GeneralConfigWidget::restoreWidgetGeometry(&bugrep_frm);
	bugrep_frm.exec();
	GeneralConfigWidget::saveWidgetGeometry(&bugrep_frm);
}

void MainWindow::removeOperations()
{
	//Clears the operation list everytime a fix is applied to the model
	if(current_model && current_model->op_list->getCurrentSize()!=0)
	{
		current_model->op_list->removeOperations();
		oper_list_wgt->updateOperationList();
	}
}

void MainWindow::arrangeObjects()
{
	if(!current_model)
		return;

	static const QString arrange_msg { tr("Rearranging objects on the canvas is an irreversible operation.") };

	bool current_scene_only = false;
	DatabaseModel::SegmentationMode seg_mode =
		current_model->getDatabaseModel()->getSegmentationMode();

	int res =	Messagebox::Rejected;

	if(seg_mode == DatabaseModel::NoSegmentation)
	{
		res = Messagebox::confirm(arrange_msg + tr(" Would like to proceed?"));

		if(Messagebox::isRejected(res))
			return;
	}
	else
	{
		//Only a real choice when the model actually has more than one scene to pick between
		if(current_model->getScenes().size() > 1)
		{
			res = Messagebox::confirm(arrange_msg + tr(" How the rearrangement should be applied?"),
																Messagebox::Confirm, Messagebox::AllButtons,
																tr("This scene only"), tr("All scenes"), tr("Cancel"),
																"", GuiUtilsNs::getIconPath("refresh"));

			if(Messagebox::isCanceled(res))
				return;

			current_scene_only = Messagebox::isAccepted(res);
		}
	}

	qApp->setOverrideCursor(Qt::WaitCursor);

	if(sender() == arrange_menu.actions().at(0))
		current_model->rearrangeSchemasInGrid(current_scene_only);
	else if(sender() == arrange_menu.actions().at(1))
		current_model->rearrangeTablesHierarchically(current_scene_only);
	else
		current_model->rearrangeTablesInSchemas(current_scene_only);

	qApp->restoreOverrideCursor();
}

void MainWindow::toggleCompactView()
{
	ModelWidget *model_wgt = nullptr;
	GeneralConfigWidget *conf_wgt = configuration_wgt->getConfigurationWidget<GeneralConfigWidget>();
	std::map<QString, attribs_map> attribs = conf_wgt->getConfigurationParams();

	attribs[Attributes::Configuration][Attributes::CompactView] = action_compact_view->isChecked() ? Attributes::True : Attributes::False;
	conf_wgt->setConfigurationSection(Attributes::Configuration, attribs[Attributes::Configuration]);

	BaseObjectView::setCompactViewEnabled(action_compact_view->isChecked());
	qApp->setOverrideCursor(Qt::WaitCursor);

	for(int idx = 0; idx < models_tbw->count(); idx++)
	{
		model_wgt = dynamic_cast<ModelWidget *>(models_tbw->widget(idx));

		if(action_compact_view->isChecked())
			model_wgt->setAllCollapseMode(BaseTable::ExtAttribsCollapsed);
		else
			model_wgt->setAllCollapseMode(BaseTable::NotCollapsed);

		model_wgt->getDatabaseModel()->setObjectsModified({ ObjectType::Table, ObjectType::ForeignTable,
																												ObjectType::View, ObjectType::Relationship,
																												ObjectType::BaseRelationship, ObjectType::Schema});
		model_wgt->updateSceneLayers();
	}

	if(current_model)
		current_model->update();

	qApp->restoreOverrideCursor();
}

void MainWindow::toggleLayersWidget(bool show)
{
	setBottomFloatingWidgetPos(layers_cfg_wgt, layers_btn);
	layers_cfg_wgt->setVisible(show);

	changelog_btn->blockSignals(true);
	changelog_btn->setChecked(false);
	changelog_wgt->setVisible(false);
	changelog_btn->blockSignals(false);
}

void MainWindow::toggleChangelogWidget(bool show)
{
	setBottomFloatingWidgetPos(changelog_wgt, changelog_btn);
	changelog_wgt->setVisible(show);

	layers_btn->blockSignals(true);
	layers_btn->setChecked(false);
	layers_cfg_wgt->setVisible(false);
	layers_btn->blockSignals(false);
}

void MainWindow::expandSceneRect()
{
	if(!current_model)
		return;

	QAction *act = qobject_cast<QAction *>(sender());
	int expand_dir = act->data().toInt();

	if(expand_dir < 0)
		current_model->adjustSceneRect(false);
	else
		current_model->expandSceneRect(static_cast<ObjectsScene::ExpandDirection>(expand_dir));
}

void MainWindow::configureMoreActionsMenu()
{
	if(!current_model)
		return;

	QList<QAction *> actions = current_model->popup_menu.actions();

	more_actions_menu.clear();
	actions.removeOne(current_model->action_new_object);
	actions.removeOne(current_model->action_quick_actions);
	actions.removeOne(current_model->action_edit);
	actions.removeOne(current_model->action_source_code);
	more_actions_menu.addActions(actions);
}

void MainWindow::registerRecentModel(const QString &filename)
{
	if(!QFileInfo::exists(filename))
		return;

	recent_models.append(filename);
	updateRecentModelsMenu();
}

void MainWindow::registerRecentModels(const QStringList &filenames)
{
	int curr_cnt = recent_models.size();

	for(auto &filename : filenames)
	{
		if(QFileInfo::exists(filename))
			recent_models.append(filename);
	}

	if(curr_cnt < recent_models.size())
		updateRecentModelsMenu();
}

void MainWindow::registerRecentModelIcon(const QString &suffix, const QIcon &file_type_icon)
{
	QString fmt_suffix = suffix;

	fmt_suffix.remove(".");
	fmt_suffix = fmt_suffix.simplified();

	if(fmt_suffix.isEmpty() || file_type_icon.isNull() ||
		 GlobalAttributes::DbModelExt.contains(suffix))
		return;

	if(!recent_models_icons.contains(fmt_suffix))
		recent_models_icons[fmt_suffix] = file_type_icon;
}

void MainWindow::installPluginWidgets()
{
	/* This lambda slot unchecks the plugin buttons when
	 * objects_btn or operations_btn are checked */
	auto uncheck_btns_in_group_lmb = [this](bool checked){
		if(checked &&
			 side_widgets_stw->currentIndex() > 0)
		{
			QPushButton *btn = nullptr;

			for(int idx = 0; idx < vert_wgts_btns_layout->count(); idx++)
			{
				btn = qobject_cast<QPushButton *>(vert_wgts_btns_layout->itemAt(idx)->widget());

				if(btn && btn != objects_btn && btn != operations_btn)
					btn->setChecked(false);
			}

			// Show the default page (Model objects / Operations list)
			side_widgets_stw->setCurrentIndex(0);
			showRightWidgetsBar();
		}
	};

	/* Check a plugin button and displays the page
	 * of the related widget in side_widgets_stw */
	auto check_btn_in_group_lmb = [this](bool checked) {
		if(!checked)
		{
			showRightWidgetsBar();
			return;
		}

		QPushButton *btn = nullptr, *sender_btn = qobject_cast<QPushButton *>(sender());
		int wgt_idx = 	sender_btn->property(Attributes::Index.toStdString().c_str()).toInt();
		side_widgets_stw->setCurrentIndex(wgt_idx);

		for(int idx = 0; idx < vert_wgts_btns_layout->count(); idx++)
		{
			btn = qobject_cast<QPushButton *>(vert_wgts_btns_layout->itemAt(idx)->widget());

			if(btn && btn != sender_btn && btn->isChecked())
			{
				btn->blockSignals(true);
				btn->setChecked(false);
				btn->blockSignals(false);
			}
		}

		model_objs_parent->setVisible(false);
		oper_list_parent->setVisible(false);
		showRightWidgetsBar();
	};

	connect(objects_btn, &QPushButton::toggled, this, uncheck_btns_in_group_lmb);
	connect(operations_btn, &QPushButton::toggled, this, uncheck_btns_in_group_lmb);

	QPushButton *act_btn = nullptr;
	QToolButton *welc_wgt_btn = nullptr;
	QWidget *m_wgt = nullptr, *x_wgt = nullptr;
	int wgt_idx = -1;

	for(auto &p_wgt : PgModelerGuiPlugin::getPluginsWidgets(this, PgModelerGuiPlugin::DockOnMainWnd))
	{
		act_btn = qobject_cast<QPushButton *>(p_wgt.action_btn);
		m_wgt = p_wgt.main_wgt;
		x_wgt = p_wgt.extra_wgt;
		welc_wgt_btn = p_wgt.welcome_wgt_btn;

		if(!act_btn)
			continue;

		/* Forcing the button to have the same features of all other buttons in the
		 * top area when they lie */
		act_btn->setIconSize(objects_btn->iconSize());
		act_btn->setFont(objects_btn->font());
		act_btn->setSizePolicy(objects_btn->sizePolicy());
		act_btn->setParent(this);

		vert_wgts_btns_layout->addWidget(act_btn);

		wgt_idx = -1;

		if(m_wgt)
			wgt_idx = side_widgets_stw->addWidget(m_wgt);

		if(x_wgt)
			plugins_info_wgts_lt->addWidget(x_wgt);

		act_btn->setProperty(Attributes::Index.toStdString().c_str(), wgt_idx);

		if(welc_wgt_btn)
		{
			welc_wgt_btn->setToolButtonStyle(welcome_wgt->new_tb->toolButtonStyle());
			welc_wgt_btn->setIconSize(welcome_wgt->new_tb->iconSize());
			GuiUtilsNs::__configureWidgetFont(welc_wgt_btn, WelcomeWidget::BtnFontFactor);
			welcome_wgt->buttons_lt->insertWidget(p_wgt.w_wgt_btn_id, welc_wgt_btn);
		}

		connect(act_btn, &QPushButton::toggled, this, check_btn_in_group_lmb);
	}
}
