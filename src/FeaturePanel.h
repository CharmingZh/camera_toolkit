#pragma once
#include <QWidget>
#include <QMap>
#include <QPointer>
#include <VmbCPP/VmbCPP.h>

class QVBoxLayout;


class FeaturePanel : public QWidget {
Q_OBJECT
public:
explicit FeaturePanel(VmbCPP::CameraPtr cam, QWidget* parent=nullptr);

	void setCamera(VmbCPP::CameraPtr cam);


signals:
void logMsg(const QString& m);


public slots:
void refresh();


private:
QWidget* makeEditor(const VmbCPP::FeaturePtr& f);


VmbCPP::CameraPtr m_cam;
QVBoxLayout* m_sections{nullptr};
};