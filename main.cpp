#include <QApplication>
#include <QPalette>
#include <QStyleFactory>
#include "src/CameraWindow.h"


int main(int argc, char *argv[]) {
	QApplication::setAttribute(Qt::AA_UseHighDpiPixmaps);
	QApplication::setHighDpiScaleFactorRoundingPolicy(Qt::HighDpiScaleFactorRoundingPolicy::PassThrough);

	QApplication app(argc, argv);
	app.setApplicationDisplayName(QStringLiteral("Alvium Vision Studio"));
	app.setStyle(QStyleFactory::create(QStringLiteral("Fusion")));

	QPalette palette;
	palette.setColor(QPalette::Window, QColor(18, 22, 28));
	palette.setColor(QPalette::WindowText, QColor(220, 226, 233));
	palette.setColor(QPalette::Base, QColor(13, 17, 23));
	palette.setColor(QPalette::AlternateBase, QColor(18, 22, 28));
	palette.setColor(QPalette::ToolTipBase, QColor(24, 28, 36));
	palette.setColor(QPalette::ToolTipText, QColor(220, 226, 233));
	palette.setColor(QPalette::Text, QColor(224, 229, 236));
	palette.setColor(QPalette::Button, QColor(24, 28, 36));
	palette.setColor(QPalette::ButtonText, QColor(235, 239, 245));
	palette.setColor(QPalette::Highlight, QColor(57, 201, 255));
	palette.setColor(QPalette::HighlightedText, QColor(13, 17, 23));
	palette.setColor(QPalette::PlaceholderText, QColor(118, 125, 140));
	app.setPalette(palette);

	app.setStyleSheet(QString::fromUtf8(R"(QToolTip {
		color: #f0f6fc;
		background-color: #202833;
		border: 1px solid #2e8fff;
		padding: 6px;
		border-radius: 6px;
	}

	QScrollBar:vertical {
		background: transparent;
		width: 12px;
		margin: 4px;
	}
	QScrollBar::handle:vertical {
		background: rgba(88, 172, 255, 0.6);
		border-radius: 6px;
		min-height: 24px;
	}
	QScrollBar::add-line:vertical,
	QScrollBar::sub-line:vertical {
		height: 0;
	}
	QScrollBar::add-page:vertical,
	QScrollBar::sub-page:vertical {
		background: transparent;
	}

	QScrollBar:horizontal {
		background: transparent;
		height: 12px;
		margin: 4px;
	}
	QScrollBar::handle:horizontal {
		background: rgba(88, 172, 255, 0.6);
		border-radius: 6px;
		min-width: 24px;
	}
	QScrollBar::add-line:horizontal,
	QScrollBar::sub-line:horizontal {
		width: 0;
	}
	QScrollBar::add-page:horizontal,
	QScrollBar::sub-page:horizontal {
		background: transparent;
	}
)") );

	CameraWindow w;
	w.resize(1360, 860);
	w.show();
	return app.exec();
}