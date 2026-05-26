// Runtime Overlay debug extension
#if !defined(DM_RELEASE) && !defined(DM_HEADLESS) && !defined(DM_DEBUG)
#define DM_DEBUG
#endif

#define MODULE_NAME RuntimeOverlay
#define LIB_NAME "runtime_overlay"

#include <dmsdk/sdk.h>
#include <dmsdk/dlib/configfile.h>
#include <dmsdk/dlib/dstrings.h>
#include <dmsdk/dlib/hash.h>
#include <dmsdk/dlib/math.h>

#include <assert.h>
#include <ctype.h>
#include <math.h>
#include <stdint.h>
#include <string.h>
#include <vector>

#if defined(DM_DEBUG)

#include "extension_imgui.h"
#include "imgui/src/imgui/imgui.h"

namespace dmRuntimeOverlay
{
    struct Context
    {
        bool                    m_Initialized;
        bool                    m_Enabled;
        dmGameObject::HRegister m_Register;
        dmGraphics::HContext    m_GraphicsContext;
        int32_t                 m_DisplayWidth;
        int32_t                 m_DisplayHeight;
        dmVMath::Matrix4        m_ViewMatrix;
        dmVMath::Matrix4        m_ProjectionMatrix;
        bool                    m_ViewProjectionConfigured;
        float                   m_HighlightColor[4];
        float                   m_HighlightSize;
        uint64_t                m_Frame;
        bool                    m_SmokeFrameLogged;
        char                    m_SearchQuery[128];
        bool                    m_SearchIndexValid;
        bool                    m_RevealSelectedInHierarchy;

        uint64_t                m_SelectedIdHash;
        char                    m_SelectedPath[1024];
        char                    m_SelectedLabel[256];
        dmGameObject::SceneNode  m_SelectedNode;
        bool                    m_SelectedNodeValid;
        dmGameObject::HInstance m_SelectedInstance;
        bool                    m_SelectedInstanceValid;
    };

    struct NodeDisplayInfo
    {
        char m_Name[128];
        char m_Type[64];
        char m_Label[256];
        char m_PathSegment[160];
        bool m_Visible;
        bool m_Enabled;
    };

    struct PathBuilder
    {
        char     m_Path[1024];
        uint32_t m_Length;
    };

    struct SearchEntry
    {
        uint64_t                m_IdHash;
        char                    m_Path[1024];
        char                    m_Name[128];
        char                    m_Label[256];
    };

    static Context g_Context;
    static std::vector<SearchEntry> g_SearchIndex;

    static void DrawRuntimeOverlay(void* user_data);

    static bool StringsEqual(const char* a, const char* b)
    {
        return a != 0 && b != 0 && strcmp(a, b) == 0;
    }

    static bool IsEmpty(const char* s)
    {
        return s == 0 || s[0] == '\0';
    }

    static bool ContainsCaseInsensitive(const char* haystack, const char* needle)
    {
        if (IsEmpty(needle))
        {
            return true;
        }
        if (IsEmpty(haystack))
        {
            return false;
        }

        for (const char* h = haystack; *h; ++h)
        {
            const char* a = h;
            const char* b = needle;
            while (*a && *b && tolower((unsigned char)*a) == tolower((unsigned char)*b))
            {
                ++a;
                ++b;
            }
            if (*b == '\0')
            {
                return true;
            }
        }
        return false;
    }

    static bool IsPathPrefix(const char* path, uint32_t path_length, const char* selected_path)
    {
        return path_length > 0 &&
               strncmp(path, selected_path, path_length) == 0 &&
               (selected_path[path_length] == '\0' || selected_path[path_length] == '/');
    }

    static const char* SceneNodeTypeToString(dmGameObject::SceneNodeType type)
    {
        switch (type)
        {
        case dmGameObject::SCENE_NODE_TYPE_COLLECTION:   return "collectionc";
        case dmGameObject::SCENE_NODE_TYPE_GAMEOBJECT:   return "goc";
        case dmGameObject::SCENE_NODE_TYPE_COMPONENT:    return "component";
        case dmGameObject::SCENE_NODE_TYPE_SUBCOMPONENT: return "subcomponent";
        default:                                         return "node";
        }
    }

    static void HashToString(uint64_t hash, char* out, uint32_t out_size)
    {
        const char* value = dmHashReverseSafe64(hash);
        if (!IsEmpty(value))
        {
            dmStrlCpy(out, value, out_size);
        }
        else
        {
            dmSnPrintf(out, out_size, "0x%016llx", (unsigned long long)hash);
        }
    }

    static const char* PropertyTypeToString(dmGameObject::SceneNodePropertyType type)
    {
        switch (type)
        {
        case dmGameObject::SCENE_NODE_PROPERTY_TYPE_NUMBER:  return "number";
        case dmGameObject::SCENE_NODE_PROPERTY_TYPE_HASH:    return "hash";
        case dmGameObject::SCENE_NODE_PROPERTY_TYPE_URL:     return "url";
        case dmGameObject::SCENE_NODE_PROPERTY_TYPE_VECTOR3: return "vector3";
        case dmGameObject::SCENE_NODE_PROPERTY_TYPE_VECTOR4: return "vector4";
        case dmGameObject::SCENE_NODE_PROPERTY_TYPE_QUAT:    return "quat";
        case dmGameObject::SCENE_NODE_PROPERTY_TYPE_BOOLEAN: return "boolean";
        case dmGameObject::SCENE_NODE_PROPERTY_TYPE_TEXT:    return "text";
        default:                                            return "unknown";
        }
    }

    static void PropertyValueToString(const dmGameObject::SceneNodeProperty* property, char* out, uint32_t out_size)
    {
        out[0] = '\0';

        switch (property->m_Type)
        {
        case dmGameObject::SCENE_NODE_PROPERTY_TYPE_HASH:
            HashToString(property->m_Value.m_Hash, out, out_size);
            break;
        case dmGameObject::SCENE_NODE_PROPERTY_TYPE_URL:
            dmStrlCpy(out, property->m_Value.m_URL, out_size);
            break;
        case dmGameObject::SCENE_NODE_PROPERTY_TYPE_TEXT:
            dmStrlCpy(out, property->m_Value.m_Text ? property->m_Value.m_Text : "", out_size);
            break;
        case dmGameObject::SCENE_NODE_PROPERTY_TYPE_NUMBER:
            dmSnPrintf(out, out_size, "%.3f", property->m_Value.m_Number);
            break;
        case dmGameObject::SCENE_NODE_PROPERTY_TYPE_VECTOR3:
            dmSnPrintf(out, out_size, "%.3f, %.3f, %.3f", property->m_Value.m_V4[0], property->m_Value.m_V4[1], property->m_Value.m_V4[2]);
            break;
        case dmGameObject::SCENE_NODE_PROPERTY_TYPE_VECTOR4:
        case dmGameObject::SCENE_NODE_PROPERTY_TYPE_QUAT:
            dmSnPrintf(out, out_size, "%.3f, %.3f, %.3f, %.3f", property->m_Value.m_V4[0], property->m_Value.m_V4[1], property->m_Value.m_V4[2], property->m_Value.m_V4[3]);
            break;
        case dmGameObject::SCENE_NODE_PROPERTY_TYPE_BOOLEAN:
            dmStrlCpy(out, property->m_Value.m_Bool ? "true" : "false", out_size);
            break;
        default:
            break;
        }
    }

    static void ReadDisplayInfo(dmGameObject::SceneNode* node, uint32_t sibling_index, NodeDisplayInfo* info)
    {
        memset(info, 0, sizeof(*info));
        info->m_Visible = true;
        info->m_Enabled = true;
        dmStrlCpy(info->m_Type, SceneNodeTypeToString(node->m_Type), sizeof(info->m_Type));

        dmGameObject::SceneNodePropertyIterator pit = dmGameObject::TraverseIterateProperties(node);
        while (dmGameObject::TraverseIteratePropertiesNext(&pit))
        {
            const char* property_name = dmHashReverseSafe64(pit.m_Property.m_NameHash);
            if (IsEmpty(property_name))
            {
                continue;
            }

            if (StringsEqual(property_name, "id") || StringsEqual(property_name, "name"))
            {
                PropertyValueToString(&pit.m_Property, info->m_Name, sizeof(info->m_Name));
            }
            else if (StringsEqual(property_name, "type"))
            {
                PropertyValueToString(&pit.m_Property, info->m_Type, sizeof(info->m_Type));
            }
            else if (StringsEqual(property_name, "visible") && pit.m_Property.m_Type == dmGameObject::SCENE_NODE_PROPERTY_TYPE_BOOLEAN)
            {
                info->m_Visible = pit.m_Property.m_Value.m_Bool;
            }
            else if (StringsEqual(property_name, "enabled") && pit.m_Property.m_Type == dmGameObject::SCENE_NODE_PROPERTY_TYPE_BOOLEAN)
            {
                info->m_Enabled = pit.m_Property.m_Value.m_Bool;
            }
        }

        if (IsEmpty(info->m_Name) && node->m_Type == dmGameObject::SCENE_NODE_TYPE_GAMEOBJECT && node->m_Instance)
        {
            HashToString(dmGameObject::GetIdentifier(node->m_Instance), info->m_Name, sizeof(info->m_Name));
        }

        const char* segment_name = !IsEmpty(info->m_Name) ? info->m_Name : info->m_Type;
        dmSnPrintf(info->m_PathSegment, sizeof(info->m_PathSegment), "%s[%u]", segment_name, sibling_index);

        if (!IsEmpty(info->m_Name))
        {
            dmSnPrintf(info->m_Label, sizeof(info->m_Label), "%s (%s)%s%s",
                info->m_Name,
                info->m_Type,
                info->m_Enabled ? "" : " [disabled]",
                info->m_Visible ? "" : " [hidden]");
        }
        else
        {
            dmSnPrintf(info->m_Label, sizeof(info->m_Label), "%s_%u%s%s",
                info->m_Type,
                sibling_index,
                info->m_Enabled ? "" : " [disabled]",
                info->m_Visible ? "" : " [hidden]");
        }
    }

    static void PathBuilderReset(PathBuilder* path)
    {
        path->m_Path[0] = '\0';
        path->m_Length = 0;
    }

    static uint32_t PathBuilderPush(PathBuilder* path, const char* segment)
    {
        uint32_t old_length = path->m_Length;
        int written = dmSnPrintf(path->m_Path + path->m_Length,
            sizeof(path->m_Path) - path->m_Length,
            "/%s",
            segment);

        if (written > 0)
        {
            uint32_t remaining = (uint32_t)(sizeof(path->m_Path) - path->m_Length);
            path->m_Length += (uint32_t)written < remaining ? (uint32_t)written : remaining - 1;
        }
        return old_length;
    }

    static void PathBuilderPop(PathBuilder* path, uint32_t length)
    {
        if (length < sizeof(path->m_Path))
        {
            path->m_Length = length;
            path->m_Path[length] = '\0';
        }
    }

    static uint64_t HashPath(const PathBuilder* path)
    {
        return dmHashBuffer64(path->m_Path, path->m_Length);
    }

    static void SelectNode(dmGameObject::SceneNode* node, const PathBuilder* path, uint64_t id_hash, const NodeDisplayInfo* info)
    {
        g_Context.m_SelectedIdHash = id_hash;
        dmStrlCpy(g_Context.m_SelectedPath, path->m_Path, sizeof(g_Context.m_SelectedPath));
        dmStrlCpy(g_Context.m_SelectedLabel, info->m_Label, sizeof(g_Context.m_SelectedLabel));
        g_Context.m_SelectedNode = *node;
        g_Context.m_SelectedNodeValid = true;
        g_Context.m_SelectedInstance = node->m_Instance;
        g_Context.m_SelectedInstanceValid = node->m_Instance != 0;
    }

    static void ClearSelectedRuntimeData()
    {
        g_Context.m_SelectedNodeValid = false;
        g_Context.m_SelectedInstance = 0;
        g_Context.m_SelectedInstanceValid = false;
    }

    static void SelectSearchEntry(const SearchEntry* entry)
    {
        g_Context.m_SelectedIdHash = entry->m_IdHash;
        dmStrlCpy(g_Context.m_SelectedPath, entry->m_Path, sizeof(g_Context.m_SelectedPath));
        dmStrlCpy(g_Context.m_SelectedLabel, entry->m_Label, sizeof(g_Context.m_SelectedLabel));
        ClearSelectedRuntimeData();
        g_Context.m_RevealSelectedInHierarchy = true;
    }

    static void BuildSearchIndexNode(dmGameObject::SceneNode* node, PathBuilder* path, uint32_t sibling_index)
    {
        NodeDisplayInfo info;
        ReadDisplayInfo(node, sibling_index, &info);

        uint32_t old_path_length = PathBuilderPush(path, info.m_PathSegment);
        uint64_t id_hash = HashPath(path);

        if (node->m_Type == dmGameObject::SCENE_NODE_TYPE_GAMEOBJECT)
        {
            SearchEntry entry;
            memset(&entry, 0, sizeof(entry));
            entry.m_IdHash = id_hash;
            dmStrlCpy(entry.m_Path, path->m_Path, sizeof(entry.m_Path));
            dmStrlCpy(entry.m_Name, info.m_Name, sizeof(entry.m_Name));
            dmStrlCpy(entry.m_Label, info.m_Label, sizeof(entry.m_Label));
            g_SearchIndex.push_back(entry);
        }

        dmGameObject::SceneNodeIterator it = dmGameObject::TraverseIterateChildren(node);
        uint32_t child_index = 0;
        while (dmGameObject::TraverseIterateNext(&it))
        {
            BuildSearchIndexNode(&it.m_Node, path, child_index);
            ++child_index;
        }

        PathBuilderPop(path, old_path_length);
    }

    static void RebuildSearchIndex()
    {
        g_SearchIndex.clear();
        g_Context.m_SearchIndexValid = false;

        if (!g_Context.m_Register)
        {
            return;
        }

        dmGameObject::SceneNode root;
        if (!dmGameObject::TraverseGetRoot(g_Context.m_Register, &root))
        {
            return;
        }

        PathBuilder path;
        PathBuilderReset(&path);
        BuildSearchIndexNode(&root, &path, 0);
        g_Context.m_SearchIndexValid = true;
    }

    static bool SearchEntryMatches(const SearchEntry* entry, const char* query)
    {
        char id_text[32];
        dmSnPrintf(id_text, sizeof(id_text), "%016llx", (unsigned long long)entry->m_IdHash);
        return ContainsCaseInsensitive(entry->m_Name, query) ||
               ContainsCaseInsensitive(entry->m_Label, query) ||
               ContainsCaseInsensitive(entry->m_Path, query) ||
               ContainsCaseInsensitive(id_text, query);
    }

    static bool ResolveSelectedNode(dmGameObject::SceneNode* node, PathBuilder* path, uint32_t sibling_index)
    {
        NodeDisplayInfo info;
        ReadDisplayInfo(node, sibling_index, &info);

        uint32_t old_path_length = PathBuilderPush(path, info.m_PathSegment);
        uint64_t id_hash = HashPath(path);
        bool found = false;

        if (node->m_Type == dmGameObject::SCENE_NODE_TYPE_GAMEOBJECT && id_hash == g_Context.m_SelectedIdHash)
        {
            SelectNode(node, path, id_hash, &info);
            found = true;
        }

        dmGameObject::SceneNodeIterator it = dmGameObject::TraverseIterateChildren(node);
        uint32_t child_index = 0;
        while (dmGameObject::TraverseIterateNext(&it))
        {
            found = ResolveSelectedNode(&it.m_Node, path, child_index) || found;
            ++child_index;
        }

        PathBuilderPop(path, old_path_length);
        return found;
    }

    static void DrawSceneNode(dmGameObject::SceneNode* node, PathBuilder* path, uint32_t sibling_index, bool is_root)
    {
        NodeDisplayInfo info;
        ReadDisplayInfo(node, sibling_index, &info);

        uint32_t old_path_length = PathBuilderPush(path, info.m_PathSegment);
        uint64_t id_hash = HashPath(path);

        ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_OpenOnArrow |
                                   ImGuiTreeNodeFlags_OpenOnDoubleClick |
                                   ImGuiTreeNodeFlags_SpanAvailWidth;

        if (id_hash == g_Context.m_SelectedIdHash)
        {
            flags |= ImGuiTreeNodeFlags_Selected;
            if (node->m_Type == dmGameObject::SCENE_NODE_TYPE_GAMEOBJECT)
            {
                SelectNode(node, path, id_hash, &info);
            }
        }

        if (is_root)
        {
            ImGui::SetNextItemOpen(true, ImGuiCond_Once);
        }
        if (g_Context.m_RevealSelectedInHierarchy && IsPathPrefix(path->m_Path, path->m_Length, g_Context.m_SelectedPath))
        {
            ImGui::SetNextItemOpen(true, ImGuiCond_Always);
        }

        ImGui::PushID((void*)(uintptr_t)id_hash);
        bool open = ImGui::TreeNodeEx(info.m_Label, flags);

        if (ImGui::IsItemClicked() && node->m_Type == dmGameObject::SCENE_NODE_TYPE_GAMEOBJECT)
        {
            SelectNode(node, path, id_hash, &info);
            g_Context.m_RevealSelectedInHierarchy = false;
        }
        if (g_Context.m_RevealSelectedInHierarchy && id_hash == g_Context.m_SelectedIdHash)
        {
            ImGui::SetScrollHereY(0.5f);
            g_Context.m_RevealSelectedInHierarchy = false;
        }

        if (open)
        {
            dmGameObject::SceneNodeIterator it = dmGameObject::TraverseIterateChildren(node);
            uint32_t child_index = 0;
            while (dmGameObject::TraverseIterateNext(&it))
            {
                DrawSceneNode(&it.m_Node, path, child_index, false);
                ++child_index;
            }
            ImGui::TreePop();
        }
        ImGui::PopID();

        PathBuilderPop(path, old_path_length);
    }

    static void DrawSearch()
    {
        ImGui::TextUnformatted("Search by id/name");
        ImGui::SetNextItemWidth(-90.0f);
        bool submit = ImGui::InputText("##SearchQuery", g_Context.m_SearchQuery, sizeof(g_Context.m_SearchQuery), ImGuiInputTextFlags_EnterReturnsTrue);
        ImGui::SameLine();
        if (ImGui::Button("Search") || submit)
        {
            RebuildSearchIndex();
        }

        if (!g_Context.m_SearchIndexValid)
        {
            ImGui::TextDisabled("Press Search to scan scene once.");
            return;
        }

        ImGui::TextDisabled("%u indexed game objects", (uint32_t)g_SearchIndex.size());
        if (IsEmpty(g_Context.m_SearchQuery))
        {
            return;
        }

        if (ImGui::BeginChild("SearchResults", ImVec2(0.0f, 120.0f), true))
        {
            uint32_t shown = 0;
            for (uint32_t i = 0; i < (uint32_t)g_SearchIndex.size(); ++i)
            {
                const SearchEntry* entry = &g_SearchIndex[i];
                if (!SearchEntryMatches(entry, g_Context.m_SearchQuery))
                {
                    continue;
                }

                ImGui::PushID((int)i);
                bool selected = entry->m_IdHash == g_Context.m_SelectedIdHash;
                if (ImGui::Selectable(entry->m_Label, selected))
                {
                    SelectSearchEntry(entry);
                }
                if (ImGui::IsItemHovered())
                {
                    ImGui::SetTooltip("%s\n%016llx", entry->m_Path, (unsigned long long)entry->m_IdHash);
                }
                ImGui::PopID();

                ++shown;
                if (shown >= 50)
                {
                    ImGui::TextDisabled("More results omitted. Narrow the search.");
                    break;
                }
            }
            if (shown == 0)
            {
                ImGui::TextDisabled("No matches");
            }
        }
        ImGui::EndChild();
    }

    static void DrawSceneHierarchy()
    {
        if (!g_Context.m_Register)
        {
            ClearSelectedRuntimeData();
            ImGui::TextUnformatted("No game object register");
            return;
        }

        dmGameObject::SceneNode root;
        if (!dmGameObject::TraverseGetRoot(g_Context.m_Register, &root))
        {
            ClearSelectedRuntimeData();
            ImGui::TextUnformatted("Scene root unavailable");
            return;
        }

        if (g_Context.m_SelectedIdHash != 0)
        {
            ClearSelectedRuntimeData();

            PathBuilder resolve_path;
            PathBuilderReset(&resolve_path);
            ResolveSelectedNode(&root, &resolve_path, 0);
        }

        PathBuilder path;
        PathBuilderReset(&path);
        DrawSceneNode(&root, &path, 0, true);
    }

    static void DrawTransformEditor()
    {
        if (!g_Context.m_SelectedInstanceValid || !g_Context.m_SelectedInstance)
        {
            ImGui::TextUnformatted("Transform unavailable");
            return;
        }

        dmGameObject::HInstance instance = g_Context.m_SelectedInstance;

        dmVMath::Point3 position = dmGameObject::GetPosition(instance);
        float pos[3] = { position.getX(), position.getY(), position.getZ() };
        if (ImGui::DragFloat3("Position", pos, 0.1f))
        {
            dmGameObject::SetPosition(instance, dmVMath::Point3(pos[0], pos[1], pos[2]));
        }

        dmVMath::Quat rotation = dmGameObject::GetRotation(instance);
        dmVMath::Vector3 euler = dmVMath::QuatToEuler(rotation.getX(), rotation.getY(), rotation.getZ(), rotation.getW());
        float rot[3] = { euler.getX(), euler.getY(), euler.getZ() };
        if (ImGui::DragFloat3("Rotation (deg)", rot, 0.1f))
        {
            dmGameObject::SetRotation(instance, dmVMath::EulerToQuat(dmVMath::Vector3(rot[0], rot[1], rot[2])));
        }

        dmVMath::Vector3 scale = dmGameObject::GetScale(instance);
        float scl[3] = { scale.getX(), scale.getY(), scale.getZ() };
        if (ImGui::DragFloat3("Scale", scl, 0.01f))
        {
            dmGameObject::SetScale(instance, dmVMath::Vector3(scl[0], scl[1], scl[2]));
        }
    }

    static void DrawSelectedHighlight()
    {
        if (!g_Context.m_SelectedInstanceValid || !g_Context.m_SelectedInstance)
        {
            return;
        }

        float window_width = 0.0f;
        float window_height = 0.0f;
        if (g_Context.m_GraphicsContext)
        {
            window_width = (float)dmGraphics::GetWindowWidth(g_Context.m_GraphicsContext);
            window_height = (float)dmGraphics::GetWindowHeight(g_Context.m_GraphicsContext);
        }
        if (window_width <= 0.0f || window_height <= 0.0f)
        {
            ImGuiIO& io = ImGui::GetIO();
            window_width = io.DisplaySize.x;
            window_height = io.DisplaySize.y;
        }
        if (window_width <= 0.0f || window_height <= 0.0f)
        {
            return;
        }

        float display_width = g_Context.m_DisplayWidth > 0 ? (float)g_Context.m_DisplayWidth : window_width;
        float display_height = g_Context.m_DisplayHeight > 0 ? (float)g_Context.m_DisplayHeight : window_height;

        dmVMath::Point3 world = dmGameObject::GetWorldPosition(g_Context.m_SelectedInstance);
        float screen_x = 0.0f;
        float screen_y = 0.0f;

        if (g_Context.m_ViewProjectionConfigured)
        {
            dmVMath::Vector4 clip = g_Context.m_ProjectionMatrix * (g_Context.m_ViewMatrix * dmVMath::Vector4(world.getX(), world.getY(), world.getZ(), 1.0f));
            float w = clip.getW();
            if (fabsf(w) < 0.00001f)
            {
                return;
            }

            float ndc_x = clip.getX() / w;
            float ndc_y = clip.getY() / w;
            screen_x = (ndc_x * 0.5f + 0.5f) * window_width;
            screen_y = (0.5f - ndc_y * 0.5f) * window_height;
        }
        else
        {
            screen_x = world.getX() * window_width / display_width;
            screen_y = window_height - (world.getY() * window_height / display_height);
        }

        ImDrawList* draw = ImGui::GetForegroundDrawList();
        ImU32 color = ImGui::ColorConvertFloat4ToU32(ImVec4(
            g_Context.m_HighlightColor[0],
            g_Context.m_HighlightColor[1],
            g_Context.m_HighlightColor[2],
            g_Context.m_HighlightColor[3]));
        float r = g_Context.m_HighlightSize;
        draw->AddCircle(ImVec2(screen_x, screen_y), r, color, 24, 2.0f);
        draw->AddLine(ImVec2(screen_x - r * 1.5f, screen_y), ImVec2(screen_x + r * 1.5f, screen_y), color, 2.0f);
        draw->AddLine(ImVec2(screen_x, screen_y - r * 1.5f), ImVec2(screen_x, screen_y + r * 1.5f), color, 2.0f);
    }

    static void DrawSelectedProperties()
    {
        if (!g_Context.m_SelectedNodeValid)
        {
            ImGui::TextUnformatted("Properties unavailable");
            return;
        }

        if (!ImGui::BeginTable("SelectedProperties", 3, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_Resizable))
        {
            return;
        }

        ImGui::TableSetupColumn("Name");
        ImGui::TableSetupColumn("Type");
        ImGui::TableSetupColumn("Value");
        ImGui::TableHeadersRow();

        dmGameObject::SceneNodePropertyIterator pit = dmGameObject::TraverseIterateProperties(&g_Context.m_SelectedNode);
        while (dmGameObject::TraverseIteratePropertiesNext(&pit))
        {
            char name[128];
            char value[256];
            HashToString(pit.m_Property.m_NameHash, name, sizeof(name));
            PropertyValueToString(&pit.m_Property, value, sizeof(value));

            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            ImGui::TextUnformatted(name);
            ImGui::TableSetColumnIndex(1);
            ImGui::TextUnformatted(PropertyTypeToString(pit.m_Property.m_Type));
            ImGui::TableSetColumnIndex(2);
            ImGui::TextWrapped("%s", value);
        }

        ImGui::EndTable();
    }

    static void DrawHighlightSettings()
    {
        ImGui::ColorEdit3("Highlight color", g_Context.m_HighlightColor, ImGuiColorEditFlags_NoInputs);
        ImGui::SameLine();
        ImGui::SetNextItemWidth(120.0f);
        ImGui::DragFloat("Size", &g_Context.m_HighlightSize, 0.1f, 1.0f, 64.0f, "%.1f");
        g_Context.m_HighlightSize = dmMath::Clamp(g_Context.m_HighlightSize, 1.0f, 64.0f);
    }

    static void DrawSelectedObject()
    {
        if (g_Context.m_SelectedIdHash == 0)
        {
            ImGui::TextUnformatted("No game object selected");
            return;
        }

        ImGui::TextWrapped("%s", g_Context.m_SelectedLabel);
        ImGui::Separator();
        ImGui::TextWrapped("Path: %s", g_Context.m_SelectedPath);
        ImGui::Text("ID: %016llx", (unsigned long long)g_Context.m_SelectedIdHash);
        ImGui::Text("Instance: %s", g_Context.m_SelectedInstanceValid ? "valid" : "invalid");
        if (!g_Context.m_SelectedInstanceValid)
        {
            ImGui::TextWrapped("Selection is stale or not currently visible in the opened hierarchy.");
        }

        ImGui::Separator();
        ImGui::TextUnformatted("Transform");
        DrawTransformEditor();

        ImGui::Separator();
        ImGui::TextUnformatted("Properties");
        DrawSelectedProperties();
    }

    static void ResetContext()
    {
        g_SearchIndex.clear();
        memset(&g_Context, 0, sizeof(g_Context));
        g_Context.m_Enabled = true;
        g_Context.m_HighlightColor[0] = 1.0f;
        g_Context.m_HighlightColor[1] = 0.86f;
        g_Context.m_HighlightColor[2] = 0.25f;
        g_Context.m_HighlightColor[3] = 1.0f;
        g_Context.m_HighlightSize = 10.0f;
    }

    static int SetEnabled(lua_State* L)
    {
        DM_LUA_STACK_CHECK(L, 0);
        g_Context.m_Enabled = lua_toboolean(L, 1) != 0;
        return 0;
    }

    static int IsEnabled(lua_State* L)
    {
        DM_LUA_STACK_CHECK(L, 1);
        lua_pushboolean(L, g_Context.m_Enabled);
        return 1;
    }

    static int Toggle(lua_State* L)
    {
        DM_LUA_STACK_CHECK(L, 1);
        g_Context.m_Enabled = !g_Context.m_Enabled;
        lua_pushboolean(L, g_Context.m_Enabled);
        return 1;
    }

    static int SetViewProjection(lua_State* L)
    {
        DM_LUA_STACK_CHECK(L, 0);
        dmVMath::Matrix4* view = dmScript::CheckMatrix4(L, 1);
        dmVMath::Matrix4* projection = dmScript::CheckMatrix4(L, 2);
        g_Context.m_ViewMatrix = *view;
        g_Context.m_ProjectionMatrix = *projection;
        g_Context.m_ViewProjectionConfigured = true;
        return 0;
    }

    static int ClearViewProjection(lua_State* L)
    {
        DM_LUA_STACK_CHECK(L, 0);
        g_Context.m_ViewProjectionConfigured = false;
        return 0;
    }

    static int SetHighlightColor(lua_State* L)
    {
        DM_LUA_STACK_CHECK(L, 0);
        g_Context.m_HighlightColor[0] = dmMath::Clamp((float)luaL_checknumber(L, 1), 0.0f, 1.0f);
        g_Context.m_HighlightColor[1] = dmMath::Clamp((float)luaL_checknumber(L, 2), 0.0f, 1.0f);
        g_Context.m_HighlightColor[2] = dmMath::Clamp((float)luaL_checknumber(L, 3), 0.0f, 1.0f);
        g_Context.m_HighlightColor[3] = dmMath::Clamp((float)luaL_optnumber(L, 4, 1.0), 0.0f, 1.0f);
        return 0;
    }

    static int SetHighlightSize(lua_State* L)
    {
        DM_LUA_STACK_CHECK(L, 0);
        g_Context.m_HighlightSize = dmMath::Clamp((float)luaL_checknumber(L, 1), 1.0f, 64.0f);
        return 0;
    }

    static const luaL_reg ModuleMethods[] =
    {
        {"set_enabled",           SetEnabled},
        {"is_enabled",            IsEnabled},
        {"toggle",                Toggle},
        {"set_view_projection",   SetViewProjection},
        {"clear_view_projection", ClearViewProjection},
        {"set_highlight_color",   SetHighlightColor},
        {"set_highlight_size",    SetHighlightSize},
        {0, 0}
    };

    static void LuaInit(lua_State* L)
    {
        int top = lua_gettop(L);
        luaL_register(L, LIB_NAME, ModuleMethods);
        lua_pop(L, 1);
        assert(top == lua_gettop(L));
    }

    static dmExtension::Result AppInitialize(dmExtension::AppParams* params)
    {
        ResetContext();
        g_Context.m_Register = dmEngine::GetGameObjectRegister(params);
        dmConfigFile::HConfig config = dmEngine::GetConfigFile(params);
        g_Context.m_DisplayWidth = dmConfigFile::GetInt(config, "display.width", 0);
        g_Context.m_DisplayHeight = dmConfigFile::GetInt(config, "display.height", 0);
        g_Context.m_Initialized = true;
        dmLogInfo("Runtime Overlay initialized (debug, enabled=%s)", g_Context.m_Enabled ? "true" : "false");
        return dmExtension::RESULT_OK;
    }

    static dmExtension::Result Initialize(dmExtension::Params* params)
    {
        LuaInit(params->m_L);
        g_Context.m_GraphicsContext = (dmGraphics::HContext)ExtensionParamsGetContextByName((ExtensionParams*)params, "graphics");
        if (!DefoldImGui_RegisterDrawCallback(DrawRuntimeOverlay, 0))
        {
            dmLogWarning("Runtime Overlay failed to register ImGui draw callback");
        }
        dmLogInfo("Registered %s extension", LIB_NAME);
        return dmExtension::RESULT_OK;
    }

    static dmExtension::Result AppFinalize(dmExtension::AppParams* params)
    {
        (void)params;
        ResetContext();
        return dmExtension::RESULT_OK;
    }

    static dmExtension::Result Finalize(dmExtension::Params* params)
    {
        (void)params;
        DefoldImGui_UnregisterDrawCallback(DrawRuntimeOverlay, 0);
        return dmExtension::RESULT_OK;
    }

    static dmExtension::Result OnUpdate(dmExtension::Params* params)
    {
        (void)params;
        if (g_Context.m_Initialized && g_Context.m_Enabled)
        {
            ++g_Context.m_Frame;
        }
        return dmExtension::RESULT_OK;
    }

    static void DrawRuntimeOverlay(void* user_data)
    {
        (void)user_data;

        if (!g_Context.m_Initialized || !g_Context.m_Enabled)
        {
            return;
        }

        ImGui::SetNextWindowSize(ImVec2(760.0f, 460.0f), ImGuiCond_FirstUseEver);
        ImGui::Begin("Runtime Overlay");
        ImGui::Text("Frame: %llu", (unsigned long long)g_Context.m_Frame);
        DrawHighlightSettings();
        ImGui::Separator();

        float available_width = ImGui::GetContentRegionAvail().x;
        float left_width = available_width * 0.48f;

        ImGui::BeginChild("Scene Hierarchy", ImVec2(left_width, 0.0f), true);
        DrawSearch();
        ImGui::Separator();
        ImGui::TextUnformatted("Scene Hierarchy");
        ImGui::Separator();
        DrawSceneHierarchy();
        ImGui::EndChild();

        ImGui::SameLine();

        ImGui::BeginChild("Selected Object", ImVec2(0.0f, 0.0f), true);
        ImGui::TextUnformatted("Selected Object");
        ImGui::Separator();
        DrawSelectedObject();
        ImGui::EndChild();

        ImGui::End();

        DrawSelectedHighlight();

        if (!g_Context.m_SmokeFrameLogged)
        {
            dmLogInfo("Runtime Overlay hierarchy rendered");
            g_Context.m_SmokeFrameLogged = true;
        }
    }

    static void OnEvent(dmExtension::Params* params, const dmExtension::Event* event)
    {
        (void)params;
        (void)event;
    }
}

DM_DECLARE_EXTENSION(MODULE_NAME, LIB_NAME,
    dmRuntimeOverlay::AppInitialize,
    dmRuntimeOverlay::AppFinalize,
    dmRuntimeOverlay::Initialize,
    dmRuntimeOverlay::OnUpdate,
    dmRuntimeOverlay::OnEvent,
    dmRuntimeOverlay::Finalize)

#else

namespace dmRuntimeOverlayNoop
{
    static dmExtension::Result Initialize(dmExtension::Params* params)
    {
        (void)params;
        dmLogInfo("Registered %s extension (noop release/headless; Lua module not registered)", LIB_NAME);
        return dmExtension::RESULT_OK;
    }

    static dmExtension::Result Finalize(dmExtension::Params* params)
    {
        (void)params;
        return dmExtension::RESULT_OK;
    }
}

DM_DECLARE_EXTENSION(MODULE_NAME, LIB_NAME,
    0,
    0,
    dmRuntimeOverlayNoop::Initialize,
    0,
    0,
    dmRuntimeOverlayNoop::Finalize)

#endif

#undef LIB_NAME
#undef MODULE_NAME
