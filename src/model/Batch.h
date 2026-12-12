#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <vector>

namespace scanapp {

struct Page {
    std::uint64_t id = 0;
    std::filesystem::path imagePath;
    bool startsNewDocument = false;
    int revision = 0;
};

struct DocumentGroup {
    int documentIndex = 0;
    std::vector<std::size_t> pageIndices;
    std::vector<Page> pages;
};

class Batch {
public:
    bool empty() const noexcept { return pages_.empty(); }
    std::size_t size() const noexcept { return pages_.size(); }

    const std::vector<Page>& pages() const noexcept { return pages_; }
    const Page& at(std::size_t index) const { return pages_.at(index); }

    std::optional<std::size_t> findById(std::uint64_t id) const noexcept;

    std::size_t appendPage(std::filesystem::path imagePath, bool startsNewDocument = false);
    std::size_t insertPage(std::size_t index, std::filesystem::path imagePath, bool startsNewDocument = false);

    bool replacePageImage(std::size_t index, std::filesystem::path imagePath);
    bool bumpRevision(std::size_t index);
    bool removePage(std::size_t index);

    bool canSplitBefore(std::size_t index) const noexcept;
    bool canMergeWithPrevious(std::size_t index) const noexcept;
    bool splitBefore(std::size_t index);
    bool mergeWithPrevious(std::size_t index);

    // Moves the page at fromIndex so it ends up at toIndex in the resulting list,
    // carrying its startsNewDocument flag with it (index 0 is normalized to false).
    bool movePage(std::size_t fromIndex, std::size_t toIndex);

    std::vector<DocumentGroup> documents() const;
    int documentCount() const noexcept;
    int documentIndexForPage(std::size_t index) const noexcept;
    int pageIndexInDocument(std::size_t index) const noexcept;
    int documentPageCountForPage(std::size_t index) const noexcept;
    std::optional<DocumentGroup> documentGroupForPage(std::size_t index) const;

    void removePagesByIds(const std::vector<std::uint64_t>& ids);
    void clear();

private:
    void normalizeFirstPage() noexcept;

    std::uint64_t nextId_ = 1;
    std::vector<Page> pages_;
};

} // namespace scanapp
