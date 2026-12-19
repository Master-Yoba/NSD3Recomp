// A file of fixed-size records, each kept once, that only grows: the Vulkan renderer's
// pipelines.bin (src/gfx/vulkan/nvn_vulkan.cpp). A 12-byte header (magic, version, record size)
// and then the records.
//
// New records are added to the end. A file that cannot be added to, because its header is
// another layout's or its last record was cut short (the game closed or the drive filled up
// midway), is written again whole, so what comes after is not read out of step.
#pragma once

#include "compat/d3_replace_file.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <string>
#include <unordered_set>
#include <vector>

class RecordList
{
public:
    RecordList(uint32_t magic, uint32_t version, uint32_t size) : m_head{magic, version, size} {}

    // The file's records, each once; none when it is missing or from another layout.
    std::vector<std::string> Read(const std::string & path)
    {
        std::vector<std::string> out;
        m_appendable = false;
        FILE * f = fopen(path.c_str(), "rb");
        if (!f)
        {
            return out;
        }
        uint32_t head[3];
        if (fread(head, 1, sizeof head, f) == sizeof head && memcmp(head, m_head, sizeof head) == 0)
        {
            std::string record(m_head[2], '\0');
            size_t got;
            while ((got = fread(&record[0], 1, record.size(), f)) == record.size())
            {
                if (Keep(record))
                {
                    out.push_back(record);
                }
            }
            m_appendable = got == 0 && !ferror(f);
        }
        fclose(f);
        return out;
    }

    // Saves the records the file does not have yet, those of an earlier call that could not be
    // saved included (so also with none given). True if there were any and they are saved.
    bool Add(const std::string & path, const std::vector<std::string> & records)
    {
        std::vector<const std::string *> fresh;
        for (const std::string & record : records)
        {
            if (Keep(record))
            {
                fresh.push_back(m_order.back());
            }
        }
        if (fresh.empty() && !m_unsaved)
        {
            return false;
        }
        m_unsaved = true;
        if (m_appendable)       // (never with records left over: what fails below clears it)
        {
            FILE * there = fopen(path.c_str(), "rb");   // ("ab" would make a missing file)
            FILE * f = there ? fopen(path.c_str(), "ab") : nullptr;
            m_appendable = f && Write(f, fresh);
            if (f)
            {
                m_appendable = fclose(f) == 0 && m_appendable;
            }
            if (there)
            {
                fclose(there);
            }
            if (m_appendable)
            {
                m_unsaved = false;
                return true;
            }
        }
        const std::string temp = path + ".tmp";
        FILE * f = fopen(temp.c_str(), "wb");
        if (!f)
        {
            return false;
        }
        bool ok = fwrite(m_head, sizeof m_head, 1, f) == 1 && Write(f, m_order);
        ok = fclose(f) == 0 && ok;
        if (!ok || !d3_replace_file(temp.c_str(), path.c_str()))
        {
            remove(temp.c_str());
            return false;       // (tried again, whole, at the next call)
        }
        m_appendable = true;
        m_unsaved = false;
        return true;
    }

private:
    bool Keep(const std::string & record)
    {
        auto added = m_known.insert(record);
        if (added.second)
        {
            m_order.push_back(&*added.first);
        }
        return added.second;
    }

    static bool Write(FILE * f, const std::vector<const std::string *> & records)
    {
        for (const std::string * record : records)
        {
            if (fwrite(record->data(), record->size(), 1, f) != 1)
            {
                return false;
            }
        }
        return true;
    }

    uint32_t m_head[3];
    std::unordered_set<std::string> m_known;
    std::vector<const std::string *> m_order;   // m_known's, oldest first
    bool m_appendable = false;      // the file ends on a whole record of this layout
    bool m_unsaved = false;         // records are known that the file may not have
};
