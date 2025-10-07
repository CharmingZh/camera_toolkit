#include "VimbaController.h"
#include "Utils.h"

#include <QDebug>
#include <QMetaObject>
#include <QStringList>

#include <algorithm>
#include <cctype>
#include <cstdint>

using namespace VmbCPP;

namespace {

QString describeCamera(const CameraPtr& cam) {
	if (!cam) {
		return QString();
	}
	std::string id;
	std::string model;
	cam->GetID(id);
	cam->GetModel(model);
	if (!id.empty() && !model.empty()) {
		return QString::fromLocal8Bit(id.c_str()) + QStringLiteral(" — ") + QString::fromLocal8Bit(model.c_str());
	}
	if (!id.empty()) {
		return QString::fromLocal8Bit(id.c_str());
	}
	if (!model.empty()) {
		return QString::fromLocal8Bit(model.c_str());
	}
	return QStringLiteral("Unknown");
}

QString errorToQString(VmbErrorType err) {
	return QStringLiteral("Vimba error (%1)").arg(static_cast<int>(err));
}

class ControllerFrameObserver : public IFrameObserver {
public:
	ControllerFrameObserver(const CameraPtr& cam, VimbaController* controller)
		: IFrameObserver(cam)
		, m_controller(controller) {}

	void FrameReceived(const FramePtr frame) override {
		if (!m_controller) {
			return;
		}
		QMetaObject::invokeMethod(
			m_controller,
			[ctrl = m_controller, frame]() { ctrl->processFrame(frame); },
			Qt::QueuedConnection);
	}

private:
	VimbaController* m_controller{nullptr};
};

CameraPtr cameraById(const CameraPtrVector& cameras, const QString& id) {
	for (const auto& cam : cameras) {
		if (!cam) {
			continue;
		}
		std::string rawId;
		cam->GetID(rawId);
		if (QString::fromLocal8Bit(rawId.c_str()).compare(id, Qt::CaseInsensitive) == 0) {
			return cam;
		}
	}
	return CameraPtr();
}

} // namespace


VimbaController::VimbaController(QObject* parent)
	: QObject(parent)
	, m_sys(VmbCPP::VmbSystem::GetInstance()) {
	VmbErrorType err = m_sys.Startup();
	if (err != VmbErrorSuccess) {
		emit errorOccured(QStringLiteral("Vimba startup failed: %1").arg(errorToQString(err)));
	}
}


VimbaController::~VimbaController() {
	stop();
	close();
	VmbErrorType err = m_sys.Shutdown();
	if (err != VmbErrorSuccess) {
		qWarning() << "Vimba shutdown returned" << static_cast<int>(err);
	}
}


QStringList VimbaController::listCameras() {
	QStringList out;
	CameraPtrVector cameras;
	if (m_sys.GetCameras(cameras) != VmbErrorSuccess) {
		return out;
	}
	for (const auto& cam : cameras) {
		if (cam) {
			std::string id;
			if (cam->GetID(id) == VmbErrorSuccess && !id.empty()) {
				out << QString::fromStdString(id);
				continue;
			}
		}
		out << describeCamera(cam);
	}
	return out;
}


bool VimbaController::open(const QString& idOrIndex) {
	close();

	CameraPtrVector cameras;
	if (m_sys.GetCameras(cameras) != VmbErrorSuccess) {
		emit errorOccured(QStringLiteral("无法获取相机列表"));
		return false;
	}

	CameraPtr candidate;
	bool okIndex = false;
	const int index = idOrIndex.toInt(&okIndex);
	if (okIndex && index >= 0 && index < static_cast<int>(cameras.size())) {
		candidate = cameras[static_cast<size_t>(index)];
	}
	if (!candidate) {
		candidate = cameraById(cameras, idOrIndex);
	}

	VmbErrorType err = VmbErrorSuccess;
	if (candidate) {
		err = candidate->Open(VmbAccessModeFull);
		if (err == VmbErrorSuccess) {
			m_cam = candidate;
		}
	} else {
		CameraPtr opened;
		err = m_sys.OpenCameraByID(idOrIndex.toLocal8Bit().constData(), VmbAccessModeFull, opened);
		if (err == VmbErrorSuccess) {
			m_cam = opened;
		}
	}

	if (err != VmbErrorSuccess || !m_cam) {
		emit errorOccured(QStringLiteral("打开相机失败: %1").arg(errorToQString(err)));
		return false;
	}

	m_observer = IFrameObserverPtr(new ControllerFrameObserver(m_cam, this));

	std::string id;
	std::string model;
	m_cam->GetID(id);
	m_cam->GetModel(model);
	emit cameraOpened(QString::fromLocal8Bit(id.c_str()), QString::fromLocal8Bit(model.c_str()));
	return true;
}


void VimbaController::close() {
	if (!m_cam) {
		return;
	}

	stop();

	try {
		m_observer.reset();
		m_cam->Close();
		emit cameraClosed();
	} catch (...) {
		emit errorOccured(QStringLiteral("关闭相机时发生异常"));
	}
	m_cam.reset();
}


bool VimbaController::start() {
	if (!m_cam) {
		emit errorOccured(QStringLiteral("请先打开相机"));
		return false;
	}
	if (m_running.loadAcquire()) {
		return true;
	}

	try {
			m_frames.clear();

			// 尽力启用链路自动协商以提升吞吐
			if (FeaturePtr autoNegotiate = feature("StreamAutoNegotiatePacketSize")) {
				bool writable = false;
				autoNegotiate->IsWritable(writable);
				if (writable) {
					bool enabled = false;
					if (autoNegotiate->GetValue(enabled) != VmbErrorSuccess || !enabled) {
						autoNegotiate->SetValue(true);
					}
				}
			}
			if (FeaturePtr adjustPacket = feature("GVSPAdjustPacketSize")) {
				adjustPacket->RunCommand();
			}

			const int kNumBuffers = 12;
		VmbUint32_t payload = 0;
		if (m_cam->GetPayloadSize(payload) != VmbErrorSuccess || payload == 0) {
			FeaturePtr payloadFeature = feature("PayloadSize");
			if (payloadFeature) {
				VmbInt64_t payloadValue = 0;
				if (payloadFeature->GetValue(payloadValue) == VmbErrorSuccess && payloadValue > 0) {
					payload = static_cast<VmbUint32_t>(payloadValue);
				}
			}
		}
		if (payload == 0) {
			payload = 4 * 1024 * 1024; // fallback buffer size
		}
		for (int i = 0; i < kNumBuffers; ++i) {
			FramePtr frame(new Frame(static_cast<VmbInt64_t>(payload)));
			if (m_observer) {
				VmbErrorType obsErr = frame->RegisterObserver(m_observer);
				if (obsErr != VmbErrorSuccess) {
					emit errorOccured(QStringLiteral("注册帧观察者失败: %1").arg(errorToQString(obsErr)));
					return false;
				}
			}
			VmbErrorType announceErr = m_cam->AnnounceFrame(frame);
			if (announceErr != VmbErrorSuccess) {
				emit errorOccured(QStringLiteral("AnnounceFrame 失败: %1").arg(errorToQString(announceErr)));
				return false;
			}
			m_frames.push_back(frame);
		}

		VmbErrorType err = m_cam->StartCapture();
		if (err != VmbErrorSuccess) {
			emit errorOccured(QStringLiteral("StartCapture 失败: %1").arg(errorToQString(err)));
			return false;
		}

		for (auto& frame : m_frames) {
				VmbErrorType queueErr = m_cam->QueueFrame(frame);
				if (queueErr != VmbErrorSuccess) {
					emit errorOccured(QStringLiteral("QueueFrame 失败: %1").arg(errorToQString(queueErr)));
				}
		}

		FeaturePtr startAcq = feature("AcquisitionStart");
		if (startAcq) {
			startAcq->RunCommand();
		}

		m_running.storeRelease(true);
		m_fpsTimer.restart();
		m_frameCount = 0;
		m_bytesAccum = 0;
		return true;
	} catch (...) {
		emit errorOccured(QStringLiteral("start() exception"));
		return false;
	}
}


void VimbaController::stop() {
	if (!m_cam) {
		return;
	}

	if (!m_running.loadAcquire()) {
		return;
	}
	m_running.storeRelease(false);

	try {
		FeaturePtr stopAcq = feature("AcquisitionStop");
		if (stopAcq) {
			stopAcq->RunCommand();
		}
		m_cam->EndCapture();
		m_cam->FlushQueue();
		m_cam->RevokeAllFrames();
		for (auto& frame : m_frames) {
			if (frame) {
				frame->UnregisterObserver();
			}
		}
		m_frames.clear();
	} catch (...) {
		emit errorOccured(QStringLiteral("stop() exception"));
	}
}


FeaturePtr VimbaController::feature(const char* name) {
	if (!m_cam || !name) {
		return FeaturePtr();
	}
	FeaturePtr f;
	m_cam->GetFeatureByName(name, f);
	return f;
}


std::vector<FeaturePtr> VimbaController::allFeatures() {
	std::vector<FeaturePtr> out;
	if (!m_cam) {
		return out;
	}
	FeaturePtrVector fs;
	if (m_cam->GetFeatures(fs) == VmbErrorSuccess) {
		out.assign(fs.begin(), fs.end());
	}
	return out;
}


void VimbaController::processFrame(const FramePtr& frame) {
	if (!frame) {
		return;
	}

	VmbFrameStatusType status = VmbFrameStatusInvalid;
	frame->GetReceiveStatus(status);

	QImage image;
	if (status == VmbFrameStatusComplete) {
		VmbUint32_t w = 0;
		VmbUint32_t h = 0;
		frame->GetWidth(w);
		frame->GetHeight(h);

		VmbPixelFormatType pf = VmbPixelFormatMono8;
		frame->GetPixelFormat(pf);

		VmbUint32_t size = 0;
		frame->GetBufferSize(size);
		const VmbUchar_t* data = nullptr;
		frame->GetImage(data);

		if (data != nullptr && w > 0 && h > 0 && pf == VmbPixelFormatMono8) {
			image = Utils::makeImageFromMono8(reinterpret_cast<const uint8_t*>(data), static_cast<int>(w), static_cast<int>(h));

			++m_frameCount;
			m_bytesAccum += size;
			const qint64 elapsedMs = m_fpsTimer.elapsed();
			if (elapsedMs > 300) {
				const double seconds = static_cast<double>(elapsedMs) / 1000.0;
				const double fps = seconds > 0.0 ? static_cast<double>(m_frameCount) / seconds : 0.0;
				const double bps = seconds > 0.0 ? static_cast<double>(m_bytesAccum) / seconds : 0.0;
				emit statsUpdated(fps, bps);
				m_fpsTimer.restart();
				m_frameCount = 0;
				m_bytesAccum = 0;
			}
		}
	}

	if (m_running.loadAcquire() && m_cam) {
		m_cam->QueueFrame(frame);
	}

	if (!image.isNull()) {
		emit frameReady(image);
	}
}