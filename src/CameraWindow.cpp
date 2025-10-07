#include "CameraWindow.h"
#include "FeaturePanel.h"
#include "ImageView.h"
#include "StatusDashboard.h"
#include "Utils.h"
#include "VimbaController.h"

#include <QAction>
#include <QCheckBox>
#include <QCloseEvent>
#include <QComboBox>
#include <QCoreApplication>
#include <QDate>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QDockWidget>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFont>
#include <QFormLayout>
#include <QFrame>
#include <QGraphicsDropShadowEffect>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLocale>
#include <QMap>
#include <QMessageBox>
#include <QPixmap>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSize>
#include <QSizePolicy>
#include <QStatusBar>
#include <QStyle>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>
#include <QVariantMap>
#include <QVBoxLayout>
#include <QStringList>
#include <QWidget>

#include <algorithm>
#include <cmath>

CameraWindow::CameraWindow(QWidget* parent)
	: QMainWindow(parent)
	, m_cam(new VimbaController(this)) {
	buildUi();

	connect(m_cam, &VimbaController::frameReady, this, &CameraWindow::onFrame);
	connect(m_cam, &VimbaController::statsUpdated, this, &CameraWindow::onStats);
	connect(m_cam, &VimbaController::cameraOpened, this, [this](const QString& id, const QString& model) {
		updateConnectionBanner(true, id, model);
		if (m_panel) {
			m_panel->setCamera(m_cam->camera());
		}
		m_streaming = false;
		updateActionStates();

		const QString descriptor = model.isEmpty() ? id : model;
		if (!descriptor.isEmpty()) {
			flashStatus(tr("已连接 %1").arg(descriptor), 2600);
		} else {
			flashStatus(tr("相机已连接"), 2600);
		}
	});
	connect(m_cam, &VimbaController::cameraClosed, this, [this]() {
		if (m_panel) {
			m_panel->setCamera(VmbCPP::CameraPtr());
		}
		m_streaming = false;
		m_latestFps = 0.0;
		m_latestBandwidth = 0.0;
		updateConnectionBanner(false);
		updateActionStates();
		if (m_status) {
			m_status->setText(tr("FPS: --  |  带宽: --"));
		}
	});
	connect(m_cam, &VimbaController::errorOccured, this, [this](const QString& msg) {
		flashStatus(msg, 4000);
	});

	reloadCameraList();
	updateActionStates();
}

void CameraWindow::buildUi() {
	setObjectName(QStringLiteral("CameraWindow"));
	setWindowTitle(tr("Alvium Vision Studio"));
	setMinimumSize(1100, 780);

	auto* toolbar = new QToolBar(tr("主控"), this);
	toolbar->setObjectName(QStringLiteral("PrimaryToolbar"));
	toolbar->setMovable(false);
	toolbar->setFloatable(false);
	toolbar->setAllowedAreas(Qt::TopToolBarArea);
	toolbar->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
	toolbar->setIconSize(QSize(22, 22));
	toolbar->setContextMenuPolicy(Qt::PreventContextMenu);
	addToolBar(Qt::TopToolBarArea, toolbar);

	m_actOpen = new QAction(QIcon(QStringLiteral(":/icons/camera_open.svg")), tr("连接"), this);
	connect(m_actOpen, &QAction::triggered, this, &CameraWindow::onOpen);
	toolbar->addAction(m_actOpen);

	m_actClose = new QAction(QIcon(QStringLiteral(":/icons/camera_close.svg")), tr("断开"), this);
	connect(m_actClose, &QAction::triggered, this, &CameraWindow::onClose);
	toolbar->addAction(m_actClose);

	toolbar->addSeparator();

	m_actStart = new QAction(QIcon(QStringLiteral(":/icons/stream_start.svg")), tr("开始取流"), this);
	m_actStart->setCheckable(true);
	connect(m_actStart, &QAction::triggered, this, &CameraWindow::onStart);
	toolbar->addAction(m_actStart);

	m_actStop = new QAction(QIcon(QStringLiteral(":/icons/stream_stop.svg")), tr("停止取流"), this);
	m_actStop->setCheckable(true);
	connect(m_actStop, &QAction::triggered, this, &CameraWindow::onStop);
	toolbar->addAction(m_actStop);

	m_actSnap = new QAction(QIcon(QStringLiteral(":/icons/snapshot.svg")), tr("快照"), this);
	connect(m_actSnap, &QAction::triggered, this, &CameraWindow::onSnap);
	toolbar->addAction(m_actSnap);

	QAction* actRefresh = new QAction(QIcon(QStringLiteral(":/icons/refresh.svg")), tr("刷新列表"), this);
	connect(actRefresh, &QAction::triggered, this, &CameraWindow::onRefreshCameras);
	toolbar->addAction(actRefresh);

	toolbar->addSeparator();

	m_actFrameAssist = new QAction(QIcon(QStringLiteral(":/icons/frame_rate.svg")), tr("帧率助手"), this);
	connect(m_actFrameAssist, &QAction::triggered, this, &CameraWindow::showFrameRateAssistant);
	toolbar->addAction(m_actFrameAssist);

	m_actAbout = new QAction(QIcon(QStringLiteral(":/icons/info.svg")), tr("关于"), this);
	connect(m_actAbout, &QAction::triggered, this, &CameraWindow::showAboutDialog);
	toolbar->addAction(m_actAbout);

	toolbar->addSeparator();

	m_cameraCombo = new QComboBox(toolbar);
	m_cameraCombo->setObjectName(QStringLiteral("CameraSelector"));
	m_cameraCombo->setEnabled(false);
	m_cameraCombo->setSizeAdjustPolicy(QComboBox::AdjustToContents);
	m_cameraCombo->setInsertPolicy(QComboBox::NoInsert);
	m_cameraCombo->addItem(tr("未检测到相机"));
	toolbar->addWidget(m_cameraCombo);

	auto* spacer = new QWidget(toolbar);
	spacer->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
	toolbar->addWidget(spacer);

	m_cameraBadge = new QLabel(tr("离线"), toolbar);
	m_cameraBadge->setObjectName(QStringLiteral("CameraBadge"));
	m_cameraBadge->setProperty("connected", false);
	m_cameraBadge->setAlignment(Qt::AlignVCenter | Qt::AlignRight);
	m_cameraBadge->setMinimumWidth(170);
	toolbar->addWidget(m_cameraBadge);

	auto* central = new QWidget(this);
	auto* rootLayout = new QVBoxLayout(central);
	rootLayout->setContentsMargins(24, 24, 24, 12);
	rootLayout->setSpacing(20);

	auto* topRow = new QHBoxLayout();
	topRow->setContentsMargins(0, 0, 0, 0);
	topRow->setSpacing(18);

	auto* header = new QWidget(central);
	header->setObjectName(QStringLiteral("HeaderPanel"));
	auto* headerLayout = new QVBoxLayout(header);
	headerLayout->setContentsMargins(0, 0, 0, 0);
	headerLayout->setSpacing(12);

	auto* titleLabel = new QLabel(tr("Alvium Vision Studio"), header);
	titleLabel->setObjectName(QStringLiteral("HeroTitle"));
	QFont titleFont = titleLabel->font();
	titleFont.setPointSizeF(titleFont.pointSizeF() + 6.0);
	titleFont.setBold(true);
	titleLabel->setFont(titleFont);
	headerLayout->addWidget(titleLabel);

	auto* metaLabel = new QLabel(tr("实时监控 · 分级调参 · 深度诊断"), header);
	metaLabel->setObjectName(QStringLiteral("HeroMeta"));
	metaLabel->setWordWrap(true);
	headerLayout->addWidget(metaLabel);

	auto* hintLabel = new QLabel(tr("通过顶部控制连接相机，右侧仪表盘将即时反馈关键指标。"), header);
	hintLabel->setObjectName(QStringLiteral("HeroHint"));
	hintLabel->setWordWrap(true);
	headerLayout->addWidget(hintLabel);

	headerLayout->addStretch(1);

	m_dashboard = new StatusDashboard(central);
	topRow->addWidget(header, 3);
	topRow->addWidget(m_dashboard, 4);
	topRow->setStretch(0, 3);
	topRow->setStretch(1, 4);
	rootLayout->addLayout(topRow);

	auto* viewerCard = new QFrame(central);
	viewerCard->setObjectName(QStringLiteral("ViewerCard"));
	auto* viewerLayout = new QGridLayout(viewerCard);
	viewerLayout->setContentsMargins(24, 24, 24, 24);
	viewerLayout->setSpacing(0);

	m_view = new ImageView(viewerCard);
	m_view->setObjectName(QStringLiteral("LiveView"));
	viewerLayout->addWidget(m_view, 0, 0);

	m_statsBadge = new QLabel(tr("等待帧…"), viewerCard);
	m_statsBadge->setObjectName(QStringLiteral("StatsBadge"));
	m_statsBadge->setAttribute(Qt::WA_TransparentForMouseEvents, true);
	viewerLayout->addWidget(m_statsBadge, 0, 0, Qt::AlignTop | Qt::AlignLeft);

	auto* viewerShadow = new QGraphicsDropShadowEffect(viewerCard);
	viewerShadow->setBlurRadius(40);
	viewerShadow->setOffset(0, 20);
	viewerShadow->setColor(QColor(12, 20, 34, 180));
	viewerCard->setGraphicsEffect(viewerShadow);

	rootLayout->addWidget(viewerCard, 1);

	setCentralWidget(central);

	m_panel = new FeaturePanel(VmbCPP::CameraPtr(), this);
	m_featureDock = new QDockWidget(tr("相机特性"), this);
	m_featureDock->setObjectName(QStringLiteral("FeatureDock"));
	m_featureDock->setAllowedAreas(Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea);
	m_featureDock->setWidget(m_panel);
	m_featureDock->setMinimumWidth(360);
	addDockWidget(Qt::RightDockWidgetArea, m_featureDock);

	connect(m_panel, &FeaturePanel::logMsg, this, [this](const QString& msg) {
		flashStatus(msg, 4000);
	});

	statusBar()->setSizeGripEnabled(false);
	statusBar()->setStyleSheet(QStringLiteral("QStatusBar { background: rgba(10,14,20,0.94); color: #8ea2c0; padding: 6px 12px; border-top: 1px solid rgba(72,132,255,0.18); }"));

	m_status = new QLabel(tr("FPS: --  |  带宽: --"), this);
	m_status->setObjectName(QStringLiteral("StatusLabel"));
	statusBar()->addPermanentWidget(m_status, 1);

	setStyleSheet(QStringLiteral(R"(
QToolBar#PrimaryToolbar {
	background: rgba(9, 14, 21, 0.95);
	border: none;
	padding: 10px 24px;
	spacing: 12px;
}
QToolBar#PrimaryToolbar QToolButton {
	color: #dee6f0;
	font-size: 12px;
	font-weight: 600;
	padding: 8px 14px;
	border-radius: 12px;
	transition: background 120ms ease;
}
QToolBar#PrimaryToolbar QToolButton:hover {
	background: rgba(80, 143, 255, 0.26);
}
QToolBar#PrimaryToolbar QToolButton:pressed {
	background: rgba(80, 143, 255, 0.4);
}
QToolBar#PrimaryToolbar QToolButton:disabled {
	color: rgba(180, 192, 210, 0.45);
	background: transparent;
}
QToolBar#PrimaryToolbar QToolButton[active="true"] {
	background: rgba(80, 143, 255, 0.58);
	color: #f3f8ff;
	border: 1px solid rgba(120, 196, 255, 0.7);
}
QToolBar#PrimaryToolbar QLabel#CameraBadge {
	padding: 8px 18px;
	font-size: 12px;
	font-weight: 700;
	border-radius: 999px;
	border: 1px solid rgba(88, 172, 255, 0.25);
	min-width: 170px;
}
QToolBar#PrimaryToolbar QLabel#CameraBadge[connected="false"] {
	background: rgba(255, 86, 86, 0.18);
	color: #ffb6bd;
	border-color: rgba(255, 106, 106, 0.32);
}
QToolBar#PrimaryToolbar QLabel#CameraBadge[connected="true"] {
	background: rgba(68, 255, 190, 0.26);
	color: #d8fff4;
	border-color: rgba(170, 251, 222, 0.48);
}
#CameraSelector {
	font-size: 12px;
	color: #d8e2f1;
	padding: 6px 10px;
	min-height: 32px;
	border-radius: 10px;
	background: rgba(24, 32, 44, 0.9);
	border: 1px solid rgba(88, 172, 255, 0.35);
}
#CameraSelector:disabled {
	color: rgba(180, 192, 210, 0.6);
	border-color: rgba(128, 138, 155, 0.3);
}
#HeaderPanel {
	background: transparent;
}
#HeroTitle {
	color: #f2f6ff;
	letter-spacing: 0.6px;
}
#HeroMeta {
	color: rgba(218, 230, 255, 0.9);
	font-size: 14px;
	font-weight: 600;
}
#HeroHint {
	color: rgba(210, 223, 245, 0.7);
	font-size: 12px;
	line-height: 1.5;
}
#ViewerCard {
	background: #0d1117;
	border-radius: 22px;
}
#StatsBadge {
	background: rgba(14, 20, 32, 0.72);
	color: #72e0ff;
	border-radius: 14px;
	padding: 10px 16px;
	font-weight: 600;
	letter-spacing: 0.6px;
}
#StatsBadge[streaming="true"] {
	background: rgba(38, 142, 255, 0.24);
	color: #a7ecff;
}
#FeatureDock {
	border: 1px solid rgba(72, 132, 255, 0.16);
}
QDockWidget#FeatureDock::title {
	background: rgba(12, 18, 28, 0.96);
	padding: 10px 14px;
	color: #9cc7ff;
	font-weight: 600;
	border-bottom: 1px solid rgba(88, 172, 255, 0.18);
}
QLabel#StatusLabel {
	color: #9fb5d6;
	font-weight: 500;
}
QScrollArea {
	border: none;
}
FeaturePanel QLabel {
	color: #d4deee;
	font-weight: 500;
}
FeaturePanel QFrame#FeatureSection {
	background: rgba(16, 24, 36, 0.86);
	border-radius: 14px;
	border: 1px solid rgba(80, 143, 255, 0.18);
	padding: 14px 18px 18px;
}
FeaturePanel QLabel#FeatureSectionHeader {
	color: #8ec5ff;
	font-size: 13px;
	font-weight: 700;
	letter-spacing: 0.35px;
	margin-bottom: 10px;
}
FeaturePanel QLineEdit,
FeaturePanel QDoubleSpinBox,
FeaturePanel QSpinBox,
FeaturePanel QComboBox,
FeaturePanel QCheckBox,
FeaturePanel QPushButton {
	background: rgba(17, 24, 34, 0.86);
	border: 1px solid rgba(88, 172, 255, 0.2);
	border-radius: 10px;
	color: #e5ecf8;
	padding: 6px 8px;
}
FeaturePanel QCheckBox::indicator {
	width: 16px;
	height: 16px;
}
FeaturePanel QPushButton {
	padding: 8px 14px;
	font-weight: 600;
	color: #7bd8ff;
}
FeaturePanel QPushButton:hover {
	background: rgba(80, 143, 255, 0.24);
}
)"));

	m_statusTimer = new QTimer(this);
	m_statusTimer->setInterval(1500);
	connect(m_statusTimer, &QTimer::timeout, this, &CameraWindow::pollCameraStatus);
	m_statusTimer->start();

	updateConnectionBanner(false);
}

void CameraWindow::reloadCameraList() {
	if (!m_cameraCombo) {
		return;
	}

	const QString previous = m_cameraCombo->currentText();
	const QStringList cams = m_cam ? m_cam->listCameras() : QStringList{};

	QSignalBlocker blocker(m_cameraCombo);
	m_cameraCombo->clear();

	if (cams.isEmpty()) {
		m_cameraCombo->addItem(tr("未检测到相机"));
		m_cameraCombo->setEnabled(false);
	} else {
		m_cameraCombo->addItems(cams);
		m_cameraCombo->setEnabled(true);
		const int idx = m_cameraCombo->findText(previous, Qt::MatchFixedString);
		if (idx >= 0) {
			m_cameraCombo->setCurrentIndex(idx);
		}
	}
}

void CameraWindow::updateConnectionBanner(bool connected, const QString& id, const QString& model) {
	if (!m_cameraBadge) {
		return;
	}

	if (connected) {
		m_lastCameraId = id;
		m_lastCameraModel = model;
	} else {
		m_lastCameraId.clear();
		m_lastCameraModel.clear();
	}

	QString descriptor;
	if (connected) {
		if (!model.isEmpty() && !id.isEmpty()) {
			descriptor = QStringLiteral("%1  ·  %2").arg(model, id);
		} else {
			descriptor = model.isEmpty() ? id : model;
		}
		m_cameraBadge->setText(tr("在线 · %1").arg(descriptor));
	} else {
		m_cameraBadge->setText(tr("离线"));
	}

	m_cameraBadge->setProperty("connected", connected);
	if (auto* s = m_cameraBadge->style()) {
		s->unpolish(m_cameraBadge);
		s->polish(m_cameraBadge);
	}

	pollCameraStatus();
}

void CameraWindow::updateActionStates() {
	const bool hasCamera = m_cam && m_cam->camera();
	if (m_actOpen) {
		m_actOpen->setEnabled(!m_streaming);
	}
	if (m_actClose) {
		m_actClose->setEnabled(hasCamera && !m_streaming);
	}
	if (m_actStart) {
		m_actStart->setEnabled(hasCamera && !m_streaming);
		m_actStart->setChecked(m_streaming);
	}
	if (m_actStop) {
		m_actStop->setEnabled(hasCamera && m_streaming);
		m_actStop->setChecked(hasCamera && m_streaming);
	}
	if (m_actSnap) {
		m_actSnap->setEnabled(hasCamera);
	}
	if (m_actFrameAssist) {
		m_actFrameAssist->setEnabled(hasCamera);
	}

	if (auto* toolbar = findChild<QToolBar*>("PrimaryToolbar")) {
		auto applyActive = [toolbar](QAction* action, bool active) {
			if (!action) {
				return;
			}
			if (QWidget* button = toolbar->widgetForAction(action)) {
				button->setProperty("active", active);
				if (auto* toolButton = qobject_cast<QToolButton*>(button)) {
					toolButton->setChecked(active);
				}
				if (auto* style = button->style()) {
					style->unpolish(button);
					style->polish(button);
				}
			}
		};
		applyActive(m_actStart, m_streaming);
		applyActive(m_actStop, hasCamera && m_streaming);
	}

	if (m_statsBadge) {
		m_statsBadge->setProperty("streaming", m_streaming);
		if (auto* s = m_statsBadge->style()) {
			s->unpolish(m_statsBadge);
			s->polish(m_statsBadge);
		}
	}
}

void CameraWindow::flashStatus(const QString& message, int timeoutMs) {
	if (auto* bar = statusBar()) {
		bar->showMessage(message, timeoutMs);
	}
}

void CameraWindow::refreshDashboard() {
	if (!m_dashboard) {
		return;
	}

	QMap<QString, QString> metrics;
	if (m_cachedMetrics.isEmpty()) {
		metrics.insert(QStringLiteral("connection"), tr("离线"));
		metrics.insert(QStringLiteral("camera"), QStringLiteral("--"));
		metrics.insert(QStringLiteral("frameRate"), QStringLiteral("--"));
		metrics.insert(QStringLiteral("bandwidth"), QStringLiteral("--"));
		metrics.insert(QStringLiteral("acqFrameRate"), QStringLiteral("--"));
		metrics.insert(QStringLiteral("acqFrameRateEnable"), QStringLiteral("--"));
		metrics.insert(QStringLiteral("exposure"), QStringLiteral("--"));
		metrics.insert(QStringLiteral("resolution"), QStringLiteral("--"));
		metrics.insert(QStringLiteral("pixelFormat"), QStringLiteral("--"));
		metrics.insert(QStringLiteral("stream"), QStringLiteral("--"));
	} else {
		for (auto it = m_cachedMetrics.cbegin(); it != m_cachedMetrics.cend(); ++it) {
			metrics.insert(it.key(), it.value().toString());
		}
	}

	m_dashboard->setMetrics(metrics);
}

void CameraWindow::pollCameraStatus() {
	QVariantMap newMetrics;
	const bool connected = m_cam && m_cam->camera();
	newMetrics.insert(QStringLiteral("connection"), connected ? tr("在线") : tr("离线"));

	QString cameraInfo;
	if (connected) {
		QString model = m_lastCameraModel;
		QString id = m_lastCameraId;
		if ((model.isEmpty() || id.isEmpty()) && m_cam) {
			if (auto cam = m_cam->camera()) {
				std::string rawModel;
				std::string rawId;
				cam->GetModel(rawModel);
				cam->GetID(rawId);
				if (model.isEmpty() && !rawModel.empty()) {
					model = QString::fromStdString(rawModel);
				}
				if (id.isEmpty() && !rawId.empty()) {
					id = QString::fromStdString(rawId);
				}
			}
		}
		if (!model.isEmpty() && !id.isEmpty()) {
			cameraInfo = QStringLiteral("%1  ·  %2").arg(model, id);
		} else if (!model.isEmpty()) {
			cameraInfo = model;
		} else if (!id.isEmpty()) {
			cameraInfo = id;
		}
	}
	newMetrics.insert(QStringLiteral("camera"), cameraInfo.isEmpty() ? QStringLiteral("--") : cameraInfo);

	if (connected && m_latestFps > 0.0) {
		newMetrics.insert(QStringLiteral("frameRate"), tr("%1 FPS").arg(QString::number(m_latestFps, 'f', 1)));
	} else {
		newMetrics.insert(QStringLiteral("frameRate"), QStringLiteral("--"));
	}

	if (connected && m_latestBandwidth > 0.0) {
		newMetrics.insert(QStringLiteral("bandwidth"), Utils::bytesHumanReadable(m_latestBandwidth));
	} else {
		newMetrics.insert(QStringLiteral("bandwidth"), QStringLiteral("--"));
	}

	if (connected) {
		const QString acqRate = readFeatureValue("AcquisitionFrameRate");
		if (!acqRate.isEmpty()) {
			newMetrics.insert(QStringLiteral("acqFrameRate"), tr("%1 FPS").arg(acqRate));
		} else {
			newMetrics.insert(QStringLiteral("acqFrameRate"), QStringLiteral("--"));
		}

		const QString acqEnable = readBoolDisplay("AcquisitionFrameRateEnable", tr("已启用"), tr("由相机自动控制"));
		newMetrics.insert(QStringLiteral("acqFrameRateEnable"), acqEnable.isEmpty() ? QStringLiteral("--") : acqEnable);

		QString exposure = readFeatureValue("ExposureTime");
		if (!exposure.isEmpty()) {
			bool ok = false;
			double micros = exposure.toDouble(&ok);
			if (ok) {
				double ms = micros / 1000.0;
				exposure = (ms >= 1.0)
					? tr("%1 ms").arg(QString::number(ms, 'f', ms < 10.0 ? 2 : 1))
					: tr("%1 μs").arg(QString::number(micros, 'f', 0));
			}
		}
		newMetrics.insert(QStringLiteral("exposure"), exposure.isEmpty() ? QStringLiteral("--") : exposure);

		const QString width = readFeatureValue("Width");
		const QString height = readFeatureValue("Height");
		QString resolution;
		if (!width.isEmpty() && !height.isEmpty()) {
			resolution = QStringLiteral("%1 × %2").arg(width, height);
		}
		newMetrics.insert(QStringLiteral("resolution"), resolution.isEmpty() ? QStringLiteral("--") : resolution);

		QString pixel = readEnumDisplay("PixelFormat");
		newMetrics.insert(QStringLiteral("pixelFormat"), pixel.isEmpty() ? QStringLiteral("--") : pixel);

		QString streamBw;
		QString streamValue = readFeatureValue("StreamBytesPerSecond");
		if (!streamValue.isEmpty()) {
			bool ok = false;
			double numeric = streamValue.toDouble(&ok);
			if (ok) {
				streamBw = Utils::bytesHumanReadable(numeric);
			}
		}
		if (streamBw.isEmpty()) {
			streamValue = readFeatureValue("DeviceStreamChannelPacketSize");
			if (!streamValue.isEmpty()) {
				streamBw = tr("包长 %1 B").arg(streamValue);
			}
		}
		newMetrics.insert(QStringLiteral("stream"), streamBw.isEmpty() ? QStringLiteral("--") : streamBw);
	} else {
		newMetrics.insert(QStringLiteral("acqFrameRate"), QStringLiteral("--"));
		newMetrics.insert(QStringLiteral("acqFrameRateEnable"), QStringLiteral("--"));
		newMetrics.insert(QStringLiteral("exposure"), QStringLiteral("--"));
		newMetrics.insert(QStringLiteral("resolution"), QStringLiteral("--"));
		newMetrics.insert(QStringLiteral("pixelFormat"), QStringLiteral("--"));
		newMetrics.insert(QStringLiteral("stream"), QStringLiteral("--"));
	}

	const bool changed = (newMetrics != m_cachedMetrics);
	if (changed || m_cachedMetrics.isEmpty()) {
		m_cachedMetrics = newMetrics;
		refreshDashboard();
	}
}

QString CameraWindow::readFeatureValue(const char* name) const {
	if (!m_cam || !name) {
		return {};
	}

	VmbCPP::FeaturePtr feature = m_cam->feature(name);
	if (!feature) {
		return {};
	}

	bool readable = false;
	if (feature->IsReadable(readable) != VmbErrorSuccess || !readable) {
		return {};
	}

	VmbFeatureDataType type = VmbFeatureDataUnknown;
	if (feature->GetDataType(type) != VmbErrorSuccess) {
		return {};
	}

	switch (type) {
	case VmbFeatureDataInt: {
		VmbInt64_t value = 0;
		if (feature->GetValue(value) == VmbErrorSuccess) {
			return QString::number(static_cast<qlonglong>(value));
		}
		break;
	}
	case VmbFeatureDataFloat: {
		double value = 0.0;
		if (feature->GetValue(value) == VmbErrorSuccess && std::isfinite(value)) {
			int precision = std::abs(value) < 1.0 ? 3 : 2;
			return QLocale::c().toString(value, 'f', precision);
		}
		break;
	}
	case VmbFeatureDataBool: {
		bool value = false;
		if (feature->GetValue(value) == VmbErrorSuccess) {
			return value ? QStringLiteral("true") : QStringLiteral("false");
		}
		break;
	}
	case VmbFeatureDataString: {
		std::string value;
		if (feature->GetValue(value) == VmbErrorSuccess) {
			return QString::fromStdString(value);
		}
		break;
	}
	case VmbFeatureDataEnum: {
		std::string value;
		if (feature->GetValue(value) == VmbErrorSuccess) {
			return QString::fromStdString(value);
		}
		break;
	}
	default:
		break;
	}

	return {};
}

QString CameraWindow::readEnumDisplay(const char* name) const {
	if (!m_cam || !name) {
		return {};
	}
	VmbCPP::FeaturePtr feature = m_cam->feature(name);
	if (!feature) {
		return {};
	}
	bool readable = false;
	if (feature->IsReadable(readable) != VmbErrorSuccess || !readable) {
		return {};
	}
	std::string current;
	if (feature->GetValue(current) != VmbErrorSuccess) {
		return {};
	}
	VmbCPP::EnumEntryVector entries;
	if (feature->GetEntries(entries) == VmbErrorSuccess) {
		for (const auto& entry : entries) {
			std::string symbol;
			entry.GetName(symbol);
			if (symbol == current) {
				std::string description;
				if (entry.GetDescription(description) == VmbErrorSuccess && !description.empty()) {
					return QString::fromStdString(description);
				}
				return QString::fromStdString(symbol);
			}
		}
	}
	return QString::fromStdString(current);
}

QString CameraWindow::readBoolDisplay(const char* name, const QString& trueText, const QString& falseText) const {
	if (!m_cam || !name) {
		return {};
	}
	VmbCPP::FeaturePtr feature = m_cam->feature(name);
	if (!feature) {
		return {};
	}
	bool readable = false;
	if (feature->IsReadable(readable) != VmbErrorSuccess || !readable) {
		return {};
	}
	bool value = false;
	if (feature->GetValue(value) == VmbErrorSuccess) {
		return value ? trueText : falseText;
	}
	return {};
}

void CameraWindow::showFrameRateAssistant() {
	if (!(m_cam && m_cam->camera())) {
		QMessageBox::information(this, tr("提示"), tr("请先连接相机以调整帧率"));
		return;
	}

	const char* frameRateCandidates[] = {"AcquisitionFrameRate", "AcquisitionFrameRateAbs"};
	VmbCPP::FeaturePtr frameRateFeature;
	for (const char* candidate : frameRateCandidates) {
		frameRateFeature = m_cam->feature(candidate);
		if (frameRateFeature) {
			break;
		}
	}

	VmbCPP::FeaturePtr enableFeature = m_cam->feature("AcquisitionFrameRateEnable");

	QDialog dialog(this);
	dialog.setWindowTitle(tr("帧率调节助手"));
	dialog.setModal(true);
	dialog.setMinimumWidth(420);

	auto* layout = new QVBoxLayout(&dialog);
	layout->setContentsMargins(20, 20, 20, 20);
	layout->setSpacing(16);

	auto* intro = new QLabel(tr("结合实时数据调整采集帧率，快速排查带宽瓶颈。"), &dialog);
	intro->setWordWrap(true);
	layout->addWidget(intro);

	auto* form = new QFormLayout();
	form->setLabelAlignment(Qt::AlignRight);
	form->setFormAlignment(Qt::AlignLeft | Qt::AlignTop);
	form->setHorizontalSpacing(18);
	form->setVerticalSpacing(12);
	layout->addLayout(form);

	auto* currentLabel = new QLabel(m_latestFps > 0.0
		? tr("%1 FPS (实时)").arg(QString::number(m_latestFps, 'f', 1))
		: tr("等待帧"), &dialog);
	form->addRow(tr("实时帧率"), currentLabel);

	auto* enableCheck = new QCheckBox(tr("启用采集帧率限制"), &dialog);
	form->addRow(QString(), enableCheck);

	auto* fpsSpin = new QDoubleSpinBox(&dialog);
	fpsSpin->setDecimals(2);
	fpsSpin->setRange(0.10, 1000.0);
	fpsSpin->setSingleStep(1.0);
	form->addRow(tr("目标帧率"), fpsSpin);

	bool frameRateWritable = false;
	double minRate = 0.0;
	double maxRate = 0.0;
	double currentRate = 0.0;
	if (frameRateFeature) {
		frameRateFeature->IsWritable(frameRateWritable);
		frameRateFeature->GetRange(minRate, maxRate);
		frameRateFeature->GetValue(currentRate);
	}

	if (frameRateWritable && maxRate > minRate) {
		fpsSpin->setRange(std::max(0.01, minRate), maxRate);
		fpsSpin->setSingleStep(std::max(0.01, (maxRate - minRate) / 100.0));
	}
	if (currentRate > 0.0) {
		fpsSpin->setValue(currentRate);
	}
	fpsSpin->setEnabled(frameRateFeature && frameRateWritable);

	bool enableWritable = false;
	bool enableDefault = true;
	if (enableFeature) {
		enableFeature->IsWritable(enableWritable);
		enableFeature->GetValue(enableDefault);
	}
	enableCheck->setChecked(enableDefault);
	enableCheck->setEnabled(enableFeature && enableWritable);

	auto* recommendation = new QLabel(&dialog);
	recommendation->setWordWrap(true);
	recommendation->setStyleSheet(QStringLiteral("color: #8eaed8;"));
	if (m_latestBandwidth > 0.0) {
		recommendation->setText(tr("当前链路估计带宽约为 %1，若出现丢帧可尝试降低采集帧率或缩小分辨率。")
			.arg(Utils::bytesHumanReadable(m_latestBandwidth)));
	} else {
		recommendation->setText(tr("当数据流稳定后，这里会给出链路带宽参考。"));
	}
	layout->addWidget(recommendation);

	auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, Qt::Horizontal, &dialog);
	buttons->button(QDialogButtonBox::Ok)->setText(tr("应用"));
	buttons->button(QDialogButtonBox::Cancel)->setText(tr("取消"));
	connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
	connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
	layout->addWidget(buttons);

	if (dialog.exec() != QDialog::Accepted) {
		return;
	}

	if (fpsSpin->isEnabled() && frameRateFeature && frameRateWritable) {
		const double target = fpsSpin->value();
		if (frameRateFeature->SetValue(target) != VmbErrorSuccess) {
			QMessageBox::warning(this, tr("设置失败"), tr("写入帧率时出现错误"));
		} else {
			flashStatus(tr("采集帧率已调整为 %1 FPS").arg(QString::number(target, 'f', 2)), 2800);
		}
	}

	if (enableCheck->isEnabled() && enableFeature && enableWritable) {
		const bool desired = enableCheck->isChecked();
		if (enableFeature->SetValue(desired) != VmbErrorSuccess) {
			QMessageBox::warning(this, tr("设置失败"), tr("无法更新帧率启用状态"));
		}
	}

	pollCameraStatus();
}

void CameraWindow::showAboutDialog() {
	QDialog dialog(this);
	dialog.setWindowTitle(tr("关于 Alvium Vision Studio"));
	dialog.setModal(true);
	dialog.setMinimumWidth(420);

	auto* layout = new QVBoxLayout(&dialog);
	layout->setContentsMargins(24, 24, 24, 24);
	layout->setSpacing(14);

	const QString version = QCoreApplication::applicationVersion().isEmpty()
		? tr("开发版")
		: QCoreApplication::applicationVersion();

	auto* heading = new QLabel(tr("<h2 style='color:#d9e6ff; margin:0;'>Alvium Vision Studio</h2>"), &dialog);
	heading->setTextFormat(Qt::RichText);
	heading->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
	layout->addWidget(heading);

	auto* versionLabel = new QLabel(tr("版本：%1").arg(version), &dialog);
	versionLabel->setStyleSheet(QStringLiteral("color:#9fb8df;"));
	layout->addWidget(versionLabel);

	auto* description = new QLabel(tr("基于 Qt 6 与 Vimba X SDK 的工业相机控制台，提供实时预览、参数调节与状态监测。"), &dialog);
	description->setWordWrap(true);
	layout->addWidget(description);

	auto* author = new QLabel(tr("作者：CharmingZh"), &dialog);
	author->setStyleSheet(QStringLiteral("color:#b4c7eb;"));
	layout->addWidget(author);

	auto* contact = new QLabel(tr("联系方式：<a href='mailto:hello@charmingzh.dev'>hello@charmingzh.dev</a>"), &dialog);
	contact->setTextFormat(Qt::RichText);
	contact->setTextInteractionFlags(Qt::TextBrowserInteraction);
	contact->setOpenExternalLinks(true);
	contact->setStyleSheet(QStringLiteral("color:#9fc5ff;"));
	layout->addWidget(contact);

	auto* homepage = new QLabel(tr("个人主页：<a href='https://charmingzh.dev'>https://charmingzh.dev</a>"), &dialog);
	homepage->setTextFormat(Qt::RichText);
	homepage->setTextInteractionFlags(Qt::TextBrowserInteraction);
	homepage->setOpenExternalLinks(true);
	homepage->setStyleSheet(QStringLiteral("color:#9fc5ff;"));
	layout->addWidget(homepage);

	auto* featureList = new QLabel(tr("• 仪表盘实时展示连接、帧率、曝光等关键指标\n"
		"• 参数面板按类别分组，快速定位所需调节项\n"
		"• 自带帧率助手、快照与刷新工具"), &dialog);
	featureList->setTextFormat(Qt::PlainText);
	featureList->setWordWrap(true);
	featureList->setStyleSheet(QStringLiteral("color:#c8d9f3;"));
	layout->addWidget(featureList);

	auto* credits = new QLabel(tr("依赖组件：Qt 6 Widgets、Allied Vision Vimba X SDK"), &dialog);
	credits->setStyleSheet(QStringLiteral("color:#879dc6;"));
	layout->addWidget(credits);

	auto* footer = new QLabel(tr("© %1 Vision Lab · 用于内部演示与调试").arg(QDate::currentDate().year()), &dialog);
	footer->setStyleSheet(QStringLiteral("color:#7c92ba;"));
	layout->addWidget(footer);

	auto* buttonBox = new QDialogButtonBox(QDialogButtonBox::Close, Qt::Horizontal, &dialog);
	buttonBox->button(QDialogButtonBox::Close)->setText(tr("关闭"));
	connect(buttonBox, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
	connect(buttonBox, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
	layout->addWidget(buttonBox);

	dialog.exec();
}

void CameraWindow::onOpen() {
	QString targetId;
	if (m_cameraCombo && m_cameraCombo->isEnabled() && m_cameraCombo->count() > 0) {
		targetId = m_cameraCombo->currentText();
	} else if (m_cam) {
		const auto cams = m_cam->listCameras();
		if (!cams.isEmpty()) {
			targetId = cams.first();
		}
	}

	if (targetId.isEmpty() || targetId == tr("未检测到相机")) {
		QMessageBox::information(this, tr("提示"), tr("当前没有可用的相机"));
		return;
	}

	if (!m_cam->open(targetId)) {
		QMessageBox::critical(this, tr("错误"), tr("相机打开失败"));
		return;
	}

	updateActionStates();
	pollCameraStatus();
}

void CameraWindow::onClose() {
	m_cam->close();
	m_streaming = false;
	m_latestFps = 0.0;
	m_latestBandwidth = 0.0;
	updateActionStates();
	pollCameraStatus();
	if (m_status) {
		m_status->setText(tr("FPS: --  |  带宽: --"));
	}
}

void CameraWindow::onStart() {
	if (!m_cam->start()) {
		QMessageBox::critical(this, tr("错误"), tr("取流启动失败"));
		return;
	}
	m_streaming = true;
	updateActionStates();
	flashStatus(tr("取流已开始"), 2500);
	if (m_statsBadge) {
		m_statsBadge->setText(tr("准备取流…"));
	}
	pollCameraStatus();
}

void CameraWindow::onStop() {
	m_cam->stop();
	if (m_streaming) {
		flashStatus(tr("取流已停止"), 2500);
	}
	m_streaming = false;
	m_latestFps = 0.0;
	m_latestBandwidth = 0.0;
	updateActionStates();
	if (m_statsBadge) {
		m_statsBadge->setText(tr("已暂停"));
	}
	pollCameraStatus();
	if (m_status) {
		m_status->setText(tr("FPS: --  |  带宽: --"));
	}
}

void CameraWindow::onSnap() {
	if (!m_cam->camera()) {
		QMessageBox::information(this, tr("提示"), tr("请先连接相机并显示图像"));
		return;
	}

	const QString filePath = QFileDialog::getSaveFileName(
		this,
		tr("保存快照"),
		QDir::currentPath() + QStringLiteral("/snap.png"),
		tr("PNG 图像 (*.png)"));

	if (filePath.isEmpty()) {
		return;
	}

	const QPixmap pm = m_view->grab();
	if (!pm.save(filePath)) {
		QMessageBox::warning(this, tr("保存失败"), tr("无法写入 %1").arg(filePath));
		return;
	}

	flashStatus(tr("快照已保存至 %1").arg(filePath), 3000);
}

void CameraWindow::onRefreshCameras() {
	reloadCameraList();
	flashStatus(tr("相机列表已刷新"), 2000);
}

void CameraWindow::onFrame(const QImage& img) {
	m_view->setImage(img);
	if (m_statsBadge && m_statsBadge->text().contains(tr("等待帧"))) {
		m_statsBadge->setText(tr("LIVE"));
	}
}

void CameraWindow::onStats(double fps, double bps) {
	const QString stats = tr("⚡ %1 FPS  ·  %2")
		.arg(QString::number(fps, 'f', 1))
		.arg(Utils::bytesHumanReadable(bps));

	if (m_statsBadge) {
		m_statsBadge->setText(stats);
	}
	if (m_status) {
		m_status->setText(stats);
	}

	m_latestFps = fps;
	m_latestBandwidth = bps;
	pollCameraStatus();
}

void CameraWindow::closeEvent(QCloseEvent* event) {
	if (m_cam) {
		if (m_streaming) {
			m_cam->stop();
		}
		if (m_cam->camera()) {
			m_cam->close();
		}
	}
	QMainWindow::closeEvent(event);
}