#pragma once
#include <QWidget>
#include <QImage>
#include <QMutex>


class ImageView : public QWidget {
Q_OBJECT
public:
explicit ImageView(QWidget* parent=nullptr);
void setImage(const QImage& img);


// ROI 交互
QRect currentRoi() const { return m_roi; }


signals:
void roiChanged(const QRect& r);


protected:
void paintEvent(QPaintEvent*) override;
void mousePressEvent(QMouseEvent*) override;
void mouseMoveEvent(QMouseEvent*) override;
void mouseReleaseEvent(QMouseEvent*) override;
void resizeEvent(QResizeEvent*) override;


private:
QImage m_image;
mutable QMutex m_mtx;
QRect m_roi;
bool m_dragging=false;
QPoint m_dragStart;
};