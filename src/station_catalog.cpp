#include "station_catalog.hpp"

#include <windows.h>
#include <shlwapi.h>
#include <xmllite.h>

#include <memory>
#include <string_view>

namespace radio_wheel {
namespace {

template<class T>
void release(T* object) {
    if (object) object->Release();
}

std::wstring attribute(IXmlReader& reader, const wchar_t* name) {
    if (reader.MoveToAttributeByName(name, nullptr) != S_OK) return {};
    const wchar_t* value = nullptr;
    UINT length = 0;
    std::wstring result;
    if (reader.GetValue(&value, &length) == S_OK) result.assign(value, length);
    reader.MoveToElement();
    return result;
}

std::string utf8(const std::wstring& value) {
    if (value.empty() || value.size() >= 256) return {};
    const auto length = static_cast<int>(value.size());
    const int bytes = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, value.data(),
                                          length, nullptr, 0, nullptr, nullptr);
    if (bytes <= 0 || bytes >= 256) return {};
    std::string result(bytes, '\0');
    WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, value.data(), length,
                        result.data(), bytes, nullptr, nullptr);
    return result;
}

bool is_logo_path(std::wstring_view path) {
    return path.size() < 200 &&
           path.starts_with(L"/ForzaUI;component/Textures/") && path.ends_with(L".png") &&
           path.find_first_of(L"\"<> &{}") == std::wstring_view::npos;
}

} // namespace

std::vector<StationLogo> read_station_logos(const std::filesystem::path& mount) {
    const auto xaml = mount / L"mediaoverride/UI/Controls/HUDRadioControl.xaml";
    IStream* file = nullptr;
    if (FAILED(SHCreateStreamOnFileEx(xaml.c_str(), STGM_READ | STGM_SHARE_DENY_NONE,
                                     FILE_ATTRIBUTE_NORMAL, FALSE, nullptr, &file))) return {};
    const std::unique_ptr<IStream, decltype(&release<IStream>)> stream(file, release<IStream>);
    IXmlReader* xml = nullptr;
    if (FAILED(CreateXmlReader(__uuidof(IXmlReader), reinterpret_cast<void**>(&xml), nullptr))) return {};
    const std::unique_ptr<IXmlReader, decltype(&release<IXmlReader>)> reader(xml, release<IXmlReader>);
    if (FAILED(reader->SetInput(stream.get()))) return {};

    std::vector<StationLogo> stations;
    std::wstring station;
    UINT trigger_depth = 0;
    XmlNodeType node;
    while (reader->Read(&node) == S_OK) {
        UINT depth = 0;
        reader->GetDepth(&depth);
        if (!station.empty() && depth <= trigger_depth) station.clear();
        if (node != XmlNodeType_Element) continue;
        const wchar_t* name = nullptr;
        UINT length = 0;
        if (reader->GetLocalName(&name, &length) != S_OK) continue;
        const std::wstring_view tag(name, length);
        if (tag == L"DataTrigger" && attribute(*reader, L"Binding") == L"{Binding StationName}") {
            station = attribute(*reader, L"Value");
            trigger_depth = depth;
        } else if (tag == L"Setter" && !station.empty() &&
                   attribute(*reader, L"Property") == L"ImageSource") {
            const auto path = attribute(*reader, L"Value");
            auto key = utf8(station);
            if (!key.empty() && is_logo_path(path)) stations.push_back({std::move(key), utf8(path)});
            station.clear();
        }
    }
    return stations;
}

} // namespace radio_wheel
