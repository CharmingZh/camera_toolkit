#include "ImageView.h"
#include <QPainter>
#include <QMouseEvent>
#include <QLinearGradient>
#include <QPen>
#include <QSizePolicy>


ImageView::ImageView(QWidget* parent) : QWidget(parent) {
	setMinimumSize(360, 240);
	setFocusPolicy(Qt::StrongFocus);
	setAttribute(Qt::WA_OpaquePaintEvent, true);
	setAttribute(Qt::WA_NoSystemBackground, true);
	setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
}


void ImageView::setImage(const QImage& img) {
QMutexLocker lk(&m_mtx);
m_image = img;
update();
}


void ImageView::paintEvent(QPaintEvent*) {
	QPainter p(this);
	p.setRenderHint(QPainter::SmoothPixmapTransform, true);

	QLinearGradient grad(rect().topLeft(), rect().bottomRight());
	grad.setColorAt(0.0, QColor(14, 19, 26));
	grad.setColorAt(1.0, QColor(11, 17, 24));
	p.fillRect(rect(), grad);

	QImage img;
	{
		QMutexLocker lk(&m_mtx);
		img = m_image;
	}

	if (!img.isNull()) {
		const QRect target = rect();
		QImage scaled = img.scaled(target.size(), Qt::KeepAspectRatio, Qt::SmoothTransformation);
		const QPoint topLeft((width() - scaled.width()) / 2, (height() - scaled.height()) / 2);
		p.drawImage(topLeft, scaled);

		if (!m_roi.isNull()) {
			QPen pen(QColor(85, 255, 192));
			pen.setWidth(2);
			pen.setStyle(Qt::DashLine);
			p.setPen(pen);
			p.drawRect(m_roi);
		}
	} else {
		p.setPen(QPen(QColor(95, 104, 122), 1, Qt::DashLine));
		const int w = width();
		const int h = height();
		for (int x = 24; x < w; x += 24) {
			p.drawLine(QPoint(x, 0), QPoint(x, h));
		}
		for (int y = 24; y < h; y += 24) {
			p.drawLine(QPoint(0, y), QPoint(w, y));
		}
		p.setPen(QPen(QColor(120, 130, 148)));
		p.drawText(rect(), Qt::AlignCenter, tr("等待图像帧..."));
	}
}


void ImageView::mousePressEvent(QMouseEvent* e) {
m_dragging = true; m_dragStart = e->pos(); m_roi = QRect(m_dragStart, QSize());
}


void ImageView::mouseMoveEvent(QMouseEvent* e) {
if (m_dragging) {
m_roi = QRect(m_dragStart, e->pos()).normalized();
update();
}
}


void ImageView::mouseReleaseEvent(QMouseEvent*) {
m_dragging = false;
emit roiChanged(m_roi);
}


void ImageView::resizeEvent(QResizeEvent*) { update(); }