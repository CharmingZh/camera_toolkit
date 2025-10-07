#include <VmbCPP/VmbCPP.h>

#include <algorithm>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

namespace {

struct SystemGuard {
	VmbCPP::VmbSystem& system;
	~SystemGuard() {
		system.Shutdown();
	}
};

struct CameraGuard {
	VmbCPP::CameraPtr& camera;
	~CameraGuard() {
		if (camera) {
			camera->Close();
		}
	}
};

std::string featureDataTypeToString(VmbFeatureDataType type) {
	switch (type) {
	case VmbFeatureDataInt:
		return "Int";
	case VmbFeatureDataFloat:
		return "Float";
	case VmbFeatureDataEnum:
		return "Enum";
	case VmbFeatureDataString:
		return "String";
	case VmbFeatureDataBool:
		return "Bool";
	case VmbFeatureDataCommand:
		return "Command";
	case VmbFeatureDataRaw:
		return "Raw";
	case VmbFeatureDataNone:
		return "None";
	default:
		return "Unknown";
	}
}

std::string sanitize(std::string value) {
	for (char& ch : value) {
		if (ch == '\n' || ch == '\r' || ch == '\t') {
			ch = ' ';
		}
	}
	return value;
}

std::string escapeCsv(const std::string& value) {
	std::string clean = sanitize(value);
	bool needQuotes = clean.find_first_of(",\"") != std::string::npos;
	if (!needQuotes) {
		return clean;
	}

	std::string escaped;
	escaped.reserve(clean.size() + 2);
	escaped.push_back('"');
	for (char ch : clean) {
		if (ch == '"') {
			escaped.push_back('"');
		}
		escaped.push_back(ch);
	}
	escaped.push_back('"');
	return escaped;
}

std::string boolToString(bool value) {
	return value ? "true" : "false";
}

} // namespace

int main() {
	using namespace VmbCPP;

	VmbSystem& system = VmbSystem::GetInstance();
	VmbErrorType err = system.Startup();
	if (err != VmbErrorSuccess) {
		std::cerr << "Vimba startup failed: " << err << '\n';
		return 1;
	}

	SystemGuard shutdownGuard{system};

	CameraPtrVector cameras;
	err = system.GetCameras(cameras);
	if (err != VmbErrorSuccess || cameras.empty()) {
		std::cerr << "No cameras available or failed to query cameras. Error: " << err << '\n';
		return 1;
	}

	CameraPtr camera = cameras.front();
	err = camera->Open(VmbAccessModeFull);
	if (err != VmbErrorSuccess) {
		std::cerr << "Failed to open camera: " << err << '\n';
		return 1;
	}

	CameraGuard closeGuard{camera};

	FeaturePtrVector features;
	err = camera->GetFeatures(features);
	if (err != VmbErrorSuccess) {
		std::cerr << "Failed to retrieve features: " << err << '\n';
		return 1;
	}

	std::vector<FeaturePtr> sorted(features.begin(), features.end());
	std::sort(sorted.begin(), sorted.end(), [](const FeaturePtr& a, const FeaturePtr& b) {
		if (!a) {
			return true;
		}
		if (!b) {
			return false;
		}
		std::string nameA;
		std::string nameB;
		a->GetName(nameA);
		b->GetName(nameB);
		return nameA < nameB;
	});

	std::ofstream out("camera_features.csv", std::ios::trunc);
	if (!out.is_open()) {
		std::cerr << "Unable to open output file camera_features.csv" << '\n';
		return 1;
	}

	std::string camId;
	std::string camModel;
	camera->GetID(camId);
	camera->GetModel(camModel);

	out << "# Camera Feature Export" << '\n';
	out << "# Camera ID," << escapeCsv(camId) << '\n';
	out << "# Camera Model," << escapeCsv(camModel) << '\n';

	out << "Name,DisplayName,Category,Type,Readable,Writable,Description" << '\n';

	for (const FeaturePtr& feature : sorted) {
		if (!feature) {
			continue;
		}

		std::string name;
		feature->GetName(name);

		std::string displayName;
		feature->GetDisplayName(displayName);
		if (displayName.empty()) {
			displayName = name;
		}

		std::string category;
		feature->GetCategory(category);

		VmbFeatureDataType dataType = VmbFeatureDataUnknown;
		feature->GetDataType(dataType);

		bool readable = false;
		feature->IsReadable(readable);

		bool writable = false;
		feature->IsWritable(writable);

		std::string description;
		feature->GetDescription(description);

		out
			<< escapeCsv(name) << ','
			<< escapeCsv(displayName) << ','
			<< escapeCsv(category) << ','
			<< escapeCsv(featureDataTypeToString(dataType)) << ','
			<< boolToString(readable) << ','
			<< boolToString(writable) << ','
			<< escapeCsv(description)
			<< '\n';
	}

	out.close();

	std::cout << "Exported " << sorted.size() << " features to camera_features.csv" << std::endl;
	return 0;
}
