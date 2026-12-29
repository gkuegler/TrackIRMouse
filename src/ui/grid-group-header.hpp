/**
 * Column headers for wxGrid with a title spanning a group of columns.
 *
 * --License Boilerplate Placeholder--
 *
 */

#pragma once

#include <utility>
#include <vector>

#include <wx/dcclient.h>
#include <wx/grid.h>
#include <wx/settings.h>

// Draws one column's header: its slice of the group title on top and its own label below.
class GroupedColumnHeaderRenderer : public wxGridColumnHeaderRendererDefault
{
public:
  GroupedColumnHeaderRenderer(wxString title, int column, int first, int count)
    : title_(std::move(title))
    , column_(column)
    , first_(first)
    , count_(count)
  {
  }

  void DrawLabel(const wxGrid& grid,
                 wxDC& dc,
                 const wxString& value,
                 const wxRect& rect,
                 int horizAlign,
                 int vertAlign,
                 int textOrientation) const override
  {
    // Columns can't be reordered, so a column starts where the preceding widths end.
    const auto column_left = [&grid](int column) {
      int left = 0;
      for (int i = 0; i < column; ++i) {
        left += grid.GetColSize(i);
      }
      return left;
    };
    const wxRect cell(column_left(column_), 0, grid.GetColSize(column_), grid.GetColLabelSize());
    const int half = cell.height / 2;

    // The group may extend past this column; each column only paints its own part.
    int group_width = 0;
    for (int i = first_; i < first_ + count_; ++i) {
      group_width += grid.GetColSize(i);
    }
    const wxRect group(column_left(first_), 0, group_width, half);

    wxDCClipper clip(dc, cell);

    // Erase the column border inside the group title, keeping the group's outer edges.
    const int left_edge = column_ == first_ ? 1 : 0;
    const int right_edge = column_ == first_ + count_ - 1 ? 1 : 0;
    {
      wxDCPenChanger pen(dc, *wxTRANSPARENT_PEN);
      wxDCBrushChanger brush(dc, wxBrush(grid.GetLabelBackgroundColour()));
      dc.DrawRectangle(cell.x + left_edge, 1, cell.width - left_edge - right_edge, half - 1);
    }
    {
      wxDCPenChanger pen(dc, wxPen(wxSystemSettings::GetColour(wxSYS_COLOUR_3DSHADOW)));
      dc.DrawLine(cell.x, half, cell.x + cell.width, half);
    }

    wxDCFontChanger font(dc, grid.GetLabelFont());
    wxDCTextColourChanger colour(dc, grid.GetLabelTextColour());
    dc.DrawLabel(title_, group, wxALIGN_CENTRE);
    dc.DrawLabel(value, wxRect(cell.x, half, cell.width, cell.height - half), wxALIGN_CENTRE);
  }

private:
  wxString title_;
  int column_;
  int first_;
  int count_;
};

class GroupedHeaderAttrProvider : public wxGridCellAttrProvider
{
public:
  // Consecutive groups of `group_size` columns, one group per title.
  GroupedHeaderAttrProvider(const std::vector<wxString>& titles, int group_size)
  {
    for (int group = 0; group < static_cast<int>(titles.size()); ++group) {
      for (int i = 0; i < group_size; ++i) {
        const int first = group * group_size;
        renderers_.emplace_back(titles[group], first + i, first, group_size);
      }
    }
  }

  const wxGridColumnHeaderRenderer& GetColumnHeaderRenderer(int col) override
  {
    if (col >= 0 && col < static_cast<int>(renderers_.size())) {
      return renderers_[col];
    }
    return wxGridCellAttrProvider::GetColumnHeaderRenderer(col);
  }

private:
  std::vector<GroupedColumnHeaderRenderer> renderers_;
};
