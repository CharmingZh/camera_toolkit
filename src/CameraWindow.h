#pragma once

#include <QImage>
#include <QMainWindow>
#include <QString>
#include <QVariantMap>

class QAction;
class QCloseEvent;
class QComboBox;
class QDockWidget;
class QLabel;
class QTimer;

class VimbaController;
class ImageView;
class FeaturePanel;
class StatusDashboard;

class CameraWindow : public QMainWindow {
	Q_OBJECT
public:
	explicit CameraWindow(QWidget* parent = nullptr);

protected:
	void closeEvent(QCloseEvent* event) override;

private slots:
	void onOpen();
	void onClose();
	void onStart();
	void onStop();
	void onSnap();
	void onRefreshCameras();

	void onFrame(const QImage& img);
	void onStats(double fps, double bps);

private:
	void buildUi();
	void reloadCameraList();
	void updateConnectionBanner(bool connected, const QString& id = {}, const QString& model = {});
	void updateActionStates();
	void flashStatus(const QString& message, int timeoutMs = 3000);
	void refreshDashboard();
	void pollCameraStatus();
	QString readFeatureValue(const char* name) const;
	QString readEnumDisplay(const char* name) const;
	QString readBoolDisplay(const char* name, const QString& trueText, const QString& falseText) const;
	void showFrameRateAssistant();
	void showAboutDialog();

	VimbaController* m_cam{nullptr};
	ImageView* m_view{nullptr};
	FeaturePanel* m_panel{nullptr};
	QDockWidget* m_featureDock{nullptr};
	QComboBox* m_cameraCombo{nullptr};
	QLabel* m_status{nullptr};
	QLabel* m_cameraBadge{nullptr};
	QLabel* m_statsBadge{nullptr};
	QAction* m_actOpen{nullptr};
	QAction* m_actAbout{nullptr};
	QAction* m_actFrameAssist{nullptr};
	QAction* m_actClose{nullptr};
	QAction* m_actStart{nullptr};
	QAction* m_actStop{nullptr};
	QAction* m_actSnap{nullptr};
	bool m_streaming{false};
	StatusDashboard* m_dashboard{nullptr};
	QTimer* m_statusTimer{nullptr};
	QString m_lastCameraId;
	QString m_lastCameraModel;
	QVariantMap m_cachedMetrics;
	double m_latestFps{0.0};
	double m_latestBandwidth{0.0};
};