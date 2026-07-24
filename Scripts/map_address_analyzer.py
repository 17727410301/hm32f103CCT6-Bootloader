#!/usr/bin/env python3
"""
Map File Address Analyzer
Analyzes .map files to find which function corresponds to a given address.
Also provides storage occupation analysis for text, bss, and data sections.
"""

import re
import os
import tkinter as tk
from tkinter import ttk, filedialog, messagebox
from dataclasses import dataclass, field
from typing import Optional, List, Dict
from collections import defaultdict
import math

@dataclass
class SymbolInfo:
    """Stores information about a symbol/function in the map file"""
    name: str
    address: int
    size: int
    source_file: str
    section: str

@dataclass
class SectionInfo:
    """Stores aggregated section information"""
    name: str
    total_size: int = 0
    symbols: List[SymbolInfo] = field(default_factory=list)
    
@dataclass
class ObjectFileInfo:
    """Stores information about an object file's contribution to each section"""
    name: str
    text_size: int = 0
    data_size: int = 0
    bss_size: int = 0
    rodata_size: int = 0
    other_size: int = 0
    
    @property
    def total_size(self) -> int:
        return self.text_size + self.data_size + self.bss_size + self.rodata_size + self.other_size
    
    @property
    def flash_size(self) -> int:
        """Flash usage = text + rodata + data (data is copied from flash to RAM)"""
        return self.text_size + self.rodata_size + self.data_size
    
    @property
    def ram_size(self) -> int:
        """RAM usage = data + bss"""
        return self.data_size + self.bss_size

class MapFileParser:
    """Parses GCC linker map files"""
    
    def __init__(self, map_file_path: str):
        self.map_file_path = map_file_path
        self.symbols: List[SymbolInfo] = []
        self.sections: Dict[str, SectionInfo] = {}
        self.object_files: Dict[str, ObjectFileInfo] = {}
        self.flash_size = 0  # Total Flash usage
        self.ram_size = 0    # Total RAM usage
        self.flash_origin = 0x08000000  # Default STM32 flash origin
        self.flash_length = 128 * 1024  # Default 128KB
        self.ram_origin = 0x20000000    # Default STM32 RAM origin
        self.ram_length = 20 * 1024     # Default 20KB
        # Actual section sizes from linker output
        self.actual_text_size = 0
        self.actual_rodata_size = 0
        self.actual_data_size = 0
        self.actual_bss_size = 0
        self._parse()
        self._analyze_storage()
    
    def _parse(self):
        """Parse the map file and extract symbol information"""
        if not os.path.exists(self.map_file_path):
            raise FileNotFoundError(f"Map file not found: {self.map_file_path}")
        
        with open(self.map_file_path, 'r', encoding='utf-8', errors='ignore') as f:
            content = f.read()
        
        # Parse memory configuration and actual section sizes
        self._parse_memory_config(content)
        self._parse_section_sizes(content)
        
        # Find "Linker script and memory map" section - only parse symbols from there
        # Everything before this (Discarded input sections) should be ignored
        linker_section_start = content.find("Linker script and memory map")
        if linker_section_start != -1:
            content_to_parse = content[linker_section_start:]
        else:
            content_to_parse = content
        
        # Pattern to match symbol entries in the map file
        # Format: .text.function_name  0xADDRESS  0xSIZE  source_file.obj
        # Only match addresses that are in Flash (0x08xxxxxx) or RAM (0x20xxxxxx) regions
        pattern = r'^\s*(\.\w+\.[\w.]+)\s+(0x(?:08|20)[0-9a-fA-F]+)\s+(0x[0-9a-fA-F]+)\s+(.+\.o(?:bj)?)'
        
        for match in re.finditer(pattern, content_to_parse, re.MULTILINE):
            section = match.group(1)
            address = int(match.group(2), 16)
            size = int(match.group(3), 16)
            source_file = match.group(4).strip()
            
            # Extract function name from section (e.g., .text.HAL_SPI_Transmit -> HAL_SPI_Transmit)
            name_parts = section.split('.')
            if len(name_parts) >= 3:
                name = '.'.join(name_parts[2:])
            else:
                name = section
            
            if size > 0:  # Only add symbols with non-zero size
                self.symbols.append(SymbolInfo(
                    name=name,
                    address=address,
                    size=size,
                    source_file=source_file,
                    section=section
                ))
        
        # Sort by address
        self.symbols.sort(key=lambda x: x.address)
    
    def _parse_memory_config(self, content: str):
        """Parse memory configuration from map file"""
        # Look for memory region table in GCC linker output
        # Format: RAM              0x20000000         0x00005000         xrw
        #         FLASH            0x08000000         0x00020000         xr
        
        # Parse FLASH region
        flash_match = re.search(r'^FLASH\s+(0x[0-9a-fA-F]+)\s+(0x[0-9a-fA-F]+)', content, re.MULTILINE)
        if flash_match:
            self.flash_origin = int(flash_match.group(1), 16)
            self.flash_length = int(flash_match.group(2), 16)
        
        # Parse RAM region
        ram_match = re.search(r'^RAM\s+(0x[0-9a-fA-F]+)\s+(0x[0-9a-fA-F]+)', content, re.MULTILINE)
        if ram_match:
            self.ram_origin = int(ram_match.group(1), 16)
            self.ram_length = int(ram_match.group(2), 16)
    
    def _parse_section_sizes(self, content: str):
        """Parse actual section sizes from linker output section summaries"""
        # Parse .text section: .text           0x08000110    0x123b4
        text_match = re.search(r'^\.text\s+0x[0-9a-fA-F]+\s+(0x[0-9a-fA-F]+)', content, re.MULTILINE)
        if text_match:
            self.actual_text_size = int(text_match.group(1), 16)
        
        # Parse .rodata section: .rodata         0x080124c4     0x3c04
        rodata_match = re.search(r'^\.rodata\s+0x[0-9a-fA-F]+\s+(0x[0-9a-fA-F]+)', content, re.MULTILINE)
        if rodata_match:
            self.actual_rodata_size = int(rodata_match.group(1), 16)
        
        # Parse .data section: .data           0x20000000      0x254 load address 0x080160c8
        data_match = re.search(r'^\.data\s+0x[0-9a-fA-F]+\s+(0x[0-9a-fA-F]+)', content, re.MULTILINE)
        if data_match:
            self.actual_data_size = int(data_match.group(1), 16)
        
        # Parse .bss section: .bss            0x20000254     0x3c2c
        bss_match = re.search(r'^\.bss\s+0x[0-9a-fA-F]+\s+(0x[0-9a-fA-F]+)', content, re.MULTILINE)
        if bss_match:
            self.actual_bss_size = int(bss_match.group(1), 16)
    
    def _analyze_storage(self):
        """Analyze storage occupation by section and object file"""
        self.sections = {
            '.text': SectionInfo('.text'),
            '.data': SectionInfo('.data'),
            '.bss': SectionInfo('.bss'),
            '.rodata': SectionInfo('.rodata'),
            '.other': SectionInfo('.other')
        }
        self.object_files = {}
        
        for symbol in self.symbols:
            # Determine section type
            section_lower = symbol.section.lower()
            if '.text' in section_lower:
                section_type = '.text'
            elif '.bss' in section_lower:
                section_type = '.bss'
            elif '.rodata' in section_lower or '.constdata' in section_lower:
                section_type = '.rodata'
            elif '.data' in section_lower:
                section_type = '.data'
            else:
                section_type = '.other'
            
            # Add to section
            self.sections[section_type].total_size += symbol.size
            self.sections[section_type].symbols.append(symbol)
            
            # Add to object file info
            obj_name = os.path.basename(symbol.source_file)
            if obj_name not in self.object_files:
                self.object_files[obj_name] = ObjectFileInfo(obj_name)
            
            obj_info = self.object_files[obj_name]
            if section_type == '.text':
                obj_info.text_size += symbol.size
            elif section_type == '.data':
                obj_info.data_size += symbol.size
            elif section_type == '.bss':
                obj_info.bss_size += symbol.size
            elif section_type == '.rodata':
                obj_info.rodata_size += symbol.size
            else:
                obj_info.other_size += symbol.size
        
        # Use actual section sizes from linker output if available (more accurate)
        # Otherwise fall back to summed symbol sizes
        if self.actual_text_size > 0:
            self.sections['.text'].total_size = self.actual_text_size
        if self.actual_rodata_size > 0:
            self.sections['.rodata'].total_size = self.actual_rodata_size
        if self.actual_data_size > 0:
            self.sections['.data'].total_size = self.actual_data_size
        if self.actual_bss_size > 0:
            self.sections['.bss'].total_size = self.actual_bss_size
        
        # Calculate total flash and RAM usage using actual linker sizes
        # Flash = .text + .rodata + .data (initial values)
        self.flash_size = (self.sections['.text'].total_size + 
                          self.sections['.rodata'].total_size + 
                          self.sections['.data'].total_size)
        # RAM = .data + .bss
        self.ram_size = (self.sections['.data'].total_size + 
                        self.sections['.bss'].total_size)
    
    def find_symbol_at_address(self, address: int) -> Optional[SymbolInfo]:
        """Find the symbol that contains the given address"""
        for symbol in self.symbols:
            if symbol.address <= address < symbol.address + symbol.size:
                return symbol
        return None
    
    def find_nearest_symbol(self, address: int) -> Optional[SymbolInfo]:
        """Find the nearest symbol before the given address"""
        nearest = None
        for symbol in self.symbols:
            if symbol.address <= address:
                nearest = symbol
            else:
                break
        return nearest
    
    def get_top_objects_by_size(self, n: int = 10, sort_by: str = 'total') -> List[ObjectFileInfo]:
        """Get top n object files by size"""
        objects = list(self.object_files.values())
        if sort_by == 'total':
            objects.sort(key=lambda x: x.total_size, reverse=True)
        elif sort_by == 'flash':
            objects.sort(key=lambda x: x.flash_size, reverse=True)
        elif sort_by == 'ram':
            objects.sort(key=lambda x: x.ram_size, reverse=True)
        elif sort_by == 'text':
            objects.sort(key=lambda x: x.text_size, reverse=True)
        elif sort_by == 'data':
            objects.sort(key=lambda x: x.data_size, reverse=True)
        elif sort_by == 'bss':
            objects.sort(key=lambda x: x.bss_size, reverse=True)
        return objects[:n]


class PieChart(tk.Canvas):
    """Custom canvas widget to draw pie charts with click-to-expand Others"""
    
    COLORS = [
        '#4e79a7', '#f28e2b', '#e15759', '#76b7b2', '#59a14f',
        '#edc948', '#b07aa1', '#ff9da7', '#9c755f', '#bab0ac',
        '#86bcb6', '#8cd17d', '#b6992d', '#499894', '#d4a5a5',
        '#a5d4a5', '#a5a5d4', '#d4d4a5', '#d4a5d4', '#a5d4d4',
    ]
    
    def __init__(self, parent, **kwargs):
        super().__init__(parent, **kwargs)
        self.data = []
        self.all_data = []  # Store all data including "Others" breakdown
        self.others_data = []  # Store items grouped into "Others"
        self.title = ""
        self.slice_regions = []  # Store slice regions for click detection
        self.legend_regions = []  # Store legend item regions for click detection
        self.bind("<Configure>", self._on_resize)
        self.bind("<Button-1>", self._on_click)
        self.bind("<Motion>", self._on_motion)
        self.tooltip = None
        self.tooltip_id = None
    
    def set_data(self, data: List[tuple], title: str = "", all_data: List[tuple] = None):
        """Set chart data as list of (label, value) tuples
        all_data: Optional full data list to extract 'Others' breakdown
        """
        self.data = data
        self.all_data = all_data if all_data else data
        self.title = title
        # Extract Others breakdown from all_data
        self._extract_others_data()
        self._draw()
    
    def _extract_others_data(self):
        """Extract items that were grouped into Others"""
        self.others_data = []
        # Find items in all_data that are not in display data (except 'Others' itself)
        display_labels = {label for label, _ in self.data if label != 'Others'}
        for label, value in self.all_data:
            if label not in display_labels and label != 'Others' and value > 0:
                self.others_data.append((label, value))
        # Sort by size descending
        self.others_data.sort(key=lambda x: x[1], reverse=True)
    
    def _on_resize(self, event):
        self._draw()
    
    def _draw(self):
        self.delete("all")
        self.slice_regions = []
        self.legend_regions = []
        
        if not self.data:
            return
        
        width = self.winfo_width()
        height = self.winfo_height()
        
        if width < 10 or height < 10:
            return
        
        # Calculate total
        total = sum(value for _, value in self.data if value > 0)
        if total == 0:
            return
        
        # Draw title
        title_height = 25
        if self.title:
            self.create_text(width // 2, 12, text=self.title, 
                           font=('Segoe UI', 10, 'bold'), fill='#d4d4d4')
        
        # Calculate pie dimensions
        legend_width = min(150, width // 3)
        chart_area_width = width - legend_width - 20
        chart_area_height = height - title_height - 10
        
        cx = chart_area_width // 2 + 10
        cy = title_height + chart_area_height // 2
        radius = min(chart_area_width, chart_area_height) // 2 - 20
        
        if radius < 20:
            return
        
        # Store pie center and radius for click detection
        self.pie_cx = cx
        self.pie_cy = cy
        self.pie_radius = radius
        
        # Draw pie slices
        start_angle = 90  # Start from top
        for i, (label, value) in enumerate(self.data):
            if value <= 0:
                continue
            
            extent = (value / total) * 360
            color = self.COLORS[i % len(self.COLORS)]
            
            self.create_arc(cx - radius, cy - radius, cx + radius, cy + radius,
                          start=start_angle, extent=-extent, fill=color, outline='#1e1e1e')
            
            # Store slice region for click detection
            self.slice_regions.append({
                'label': label,
                'value': value,
                'start_angle': start_angle,
                'extent': extent,
                'color': color
            })
            start_angle -= extent
        
        # Draw legend
        legend_x = chart_area_width + 20
        legend_y = title_height + 10
        line_height = 18
        
        for i, (label, value) in enumerate(self.data):
            if value <= 0:
                continue
            
            if legend_y + line_height > height - 10:
                break
            
            color = self.COLORS[i % len(self.COLORS)]
            percent = (value / total) * 100
            
            # Color box
            self.create_rectangle(legend_x, legend_y, legend_x + 12, legend_y + 12,
                                fill=color, outline='#1e1e1e')
            
            # Label with percentage - highlight "Others" as clickable
            display_label = label[:15] + '..' if len(label) > 17 else label
            if label == 'Others' and self.others_data:
                text = f"{display_label}: {self._format_size(value)} ▼"
                text_color = '#ffcc00'  # Yellow for clickable
            else:
                text = f"{display_label}: {self._format_size(value)}"
                text_color = '#d4d4d4'
            
            self.create_text(legend_x + 16, legend_y + 6, text=text,
                           anchor='w', font=('Consolas', 8), fill=text_color)
            
            # Store legend region for click detection
            self.legend_regions.append({
                'label': label,
                'value': value,
                'x1': legend_x,
                'y1': legend_y,
                'x2': legend_x + 150,
                'y2': legend_y + line_height
            })
            
            legend_y += line_height
    
    def _on_click(self, event):
        """Handle click events on the pie chart"""
        # Check if clicked on legend item
        for region in self.legend_regions:
            if (region['x1'] <= event.x <= region['x2'] and 
                region['y1'] <= event.y <= region['y2']):
                if region['label'] == 'Others' and self.others_data:
                    self._show_others_popup(event)
                return
        
        # Check if clicked on pie slice (Others)
        if hasattr(self, 'pie_cx') and hasattr(self, 'pie_cy'):
            dx = event.x - self.pie_cx
            dy = event.y - self.pie_cy
            dist = math.sqrt(dx*dx + dy*dy)
            if dist <= self.pie_radius:
                # Calculate angle from click position
                angle = math.degrees(math.atan2(-dy, dx))
                if angle < 0:
                    angle += 360
                
                # Find which slice was clicked
                for region in self.slice_regions:
                    start = region['start_angle'] % 360
                    extent = region['extent']
                    end = (start - extent) % 360
                    
                    # Check if angle is within this slice
                    if extent > 0:
                        if start > end:
                            in_slice = (angle <= start and angle >= end) or (start < 360 and angle > end)
                        else:
                            in_slice = angle <= start or angle >= end
                        
                        # Simplified check
                        normalized_angle = (90 - angle) % 360
                        if region['label'] == 'Others' and self.others_data:
                            self._show_others_popup(event)
                            return
    
    def _on_motion(self, event):
        """Handle mouse motion for tooltips"""
        # Check if hovering over Others legend item
        for region in self.legend_regions:
            if (region['x1'] <= event.x <= region['x2'] and 
                region['y1'] <= event.y <= region['y2']):
                if region['label'] == 'Others' and self.others_data:
                    self._show_tooltip(event, "Click to see breakdown")
                    return
        self._hide_tooltip()
    
    def _show_tooltip(self, event, text):
        """Show a tooltip at the cursor position"""
        if self.tooltip_id:
            self.after_cancel(self.tooltip_id)
        
        if self.tooltip:
            self.tooltip.destroy()
        
        self.tooltip = tk.Toplevel(self)
        self.tooltip.wm_overrideredirect(True)
        self.tooltip.wm_geometry(f"+{event.x_root+10}+{event.y_root+10}")
        
        label = tk.Label(self.tooltip, text=text, justify='left',
                        background="#2d2d2d", foreground="#d4d4d4",
                        relief='solid', borderwidth=1,
                        font=('Consolas', 9))
        label.pack()
        
        self.tooltip_id = self.after(2000, self._hide_tooltip)
    
    def _hide_tooltip(self):
        """Hide the tooltip"""
        if self.tooltip:
            self.tooltip.destroy()
            self.tooltip = None
        if self.tooltip_id:
            self.after_cancel(self.tooltip_id)
            self.tooltip_id = None
    
    def _show_others_popup(self, event):
        """Show a popup with breakdown of 'Others' category"""
        if not self.others_data:
            return
        
        popup = tk.Toplevel(self)
        popup.title("Others Breakdown")
        popup.geometry("450x400")
        popup.configure(bg='#1e1e1e')
        
        # Make it modal
        popup.transient(self.winfo_toplevel())
        popup.grab_set()
        
        # Header
        header = tk.Label(popup, text=f"'Others' Category Breakdown ({len(self.others_data)} items)",
                         font=('Segoe UI', 11, 'bold'), bg='#1e1e1e', fg='#d4d4d4')
        header.pack(pady=(10, 5))
        
        total_others = sum(v for _, v in self.others_data)
        total_label = tk.Label(popup, text=f"Total: {self._format_size(total_others)}",
                              font=('Consolas', 10), bg='#1e1e1e', fg='#9cdcfe')
        total_label.pack(pady=(0, 10))
        
        # Treeview for items
        tree_frame = ttk.Frame(popup)
        tree_frame.pack(fill=tk.BOTH, expand=True, padx=10, pady=5)
        
        tree = ttk.Treeview(tree_frame, columns=('name', 'size', 'percent'), show='headings', height=15)
        tree.heading('name', text='Object File')
        tree.heading('size', text='Size')
        tree.heading('percent', text='% of Others')
        tree.column('name', width=250, minwidth=150)
        tree.column('size', width=80, minwidth=60, anchor='e')
        tree.column('percent', width=70, minwidth=50, anchor='e')
        
        vsb = ttk.Scrollbar(tree_frame, orient="vertical", command=tree.yview)
        tree.configure(yscrollcommand=vsb.set)
        tree.pack(side=tk.LEFT, fill=tk.BOTH, expand=True)
        vsb.pack(side=tk.RIGHT, fill=tk.Y)
        
        # Populate treeview
        for name, size in self.others_data:
            pct = (size / total_others * 100) if total_others > 0 else 0
            tree.insert('', 'end', values=(name, self._format_size(size), f"{pct:.1f}%"))
        
        # Close button
        btn_frame = ttk.Frame(popup)
        btn_frame.pack(pady=10)
        close_btn = ttk.Button(btn_frame, text="Close", command=popup.destroy)
        close_btn.pack()
        
        # Center popup relative to parent
        popup.update_idletasks()
        x = self.winfo_rootx() + (self.winfo_width() // 2) - (popup.winfo_width() // 2)
        y = self.winfo_rooty() + (self.winfo_height() // 2) - (popup.winfo_height() // 2)
        popup.geometry(f"+{x}+{y}")
    
    def _format_size(self, size: int) -> str:
        """Format size in human readable format"""
        if size >= 1024 * 1024:
            return f"{size / (1024 * 1024):.1f}M"
        elif size >= 1024:
            return f"{size / 1024:.1f}K"
        else:
            return f"{size}B"


class BarChart(tk.Canvas):
    """Custom canvas widget to draw horizontal bar charts"""
    
    COLORS = {
        'text': '#4e79a7',
        'data': '#f28e2b', 
        'bss': '#e15759',
        'rodata': '#76b7b2',
        'other': '#59a14f'
    }
    
    def __init__(self, parent, **kwargs):
        super().__init__(parent, **kwargs)
        self.data = []
        self.title = ""
        self.mode = 'flash'  # 'flash' or 'ram'
        self.bind("<Configure>", self._on_resize)
    
    def set_data(self, data: List[ObjectFileInfo], title: str = "", mode: str = 'flash'):
        """Set chart data as list of ObjectFileInfo
        mode: 'flash' shows text+rodata+data, 'ram' shows data+bss
        """
        self.data = data
        self.title = title
        self.mode = mode
        self._draw()
    
    def _on_resize(self, event):
        self._draw()
    
    def _draw(self):
        self.delete("all")
        
        if not self.data:
            return
        
        width = self.winfo_width()
        height = self.winfo_height()
        
        if width < 100 or height < 50:
            return
        
        # Draw title
        title_height = 25
        if self.title:
            self.create_text(width // 2, 12, text=self.title,
                           font=('Segoe UI', 10, 'bold'), fill='#d4d4d4')
        
        # Calculate max value for scaling based on mode
        if self.mode == 'flash':
            max_size = max(obj.flash_size for obj in self.data) if self.data else 1
        else:  # ram
            max_size = max(obj.ram_size for obj in self.data) if self.data else 1
        
        if max_size == 0:
            max_size = 1
        
        # Layout
        label_width = 120
        bar_start_x = label_width + 10
        bar_max_width = width - bar_start_x - 80
        bar_height = 16
        bar_spacing = 22
        
        y = title_height + 10
        
        for obj in self.data:
            if y + bar_height > height - 30:
                break
            
            # Draw label
            label = obj.name[:18] + '..' if len(obj.name) > 20 else obj.name
            self.create_text(label_width, y + bar_height // 2, text=label,
                           anchor='e', font=('Consolas', 8), fill='#d4d4d4')
            
            # Draw stacked bar based on mode
            x = bar_start_x
            if self.mode == 'flash':
                sections = [
                    ('text', obj.text_size),
                    ('rodata', obj.rodata_size),
                    ('data', obj.data_size),
                ]
                total_size = obj.flash_size
            else:  # ram
                sections = [
                    ('data', obj.data_size),
                    ('bss', obj.bss_size),
                ]
                total_size = obj.ram_size
            
            for section_name, section_size in sections:
                if section_size > 0:
                    bar_width = (section_size / max_size) * bar_max_width
                    self.create_rectangle(x, y, x + bar_width, y + bar_height,
                                        fill=self.COLORS[section_name], outline='')
                    x += bar_width
            
            # Draw size label
            self.create_text(x + 5, y + bar_height // 2, text=self._format_size(total_size),
                           anchor='w', font=('Consolas', 8), fill='#d4d4d4')
            
            y += bar_spacing
        
        # Draw legend at bottom
        legend_y = height - 20
        legend_x = bar_start_x
        if self.mode == 'flash':
            legend_items = [('text', '.text'), ('rodata', '.rodata'), ('data', '.data')]
        else:
            legend_items = [('data', '.data'), ('bss', '.bss')]
        
        for section_key, section_name in legend_items:
            color = self.COLORS[section_key]
            self.create_rectangle(legend_x, legend_y, legend_x + 10, legend_y + 10,
                                fill=color, outline='')
            self.create_text(legend_x + 14, legend_y + 5, text=section_name,
                           anchor='w', font=('Consolas', 8), fill='#d4d4d4')
            legend_x += 70
    
    def _format_size(self, size: int) -> str:
        if size >= 1024 * 1024:
            return f"{size / (1024 * 1024):.1f}M"
        elif size >= 1024:
            return f"{size / 1024:.1f}K"
        else:
            return f"{size}B"


class UsageBar(tk.Canvas):
    """Custom canvas widget to draw memory usage bar"""
    
    def __init__(self, parent, **kwargs):
        super().__init__(parent, **kwargs)
        self.used = 0
        self.total = 1
        self.label = ""
        self.bind("<Configure>", self._on_resize)
    
    def set_usage(self, used: int, total: int, label: str = ""):
        self.used = used
        self.total = total if total > 0 else 1
        self.label = label
        self._draw()
    
    def _on_resize(self, event):
        self._draw()
    
    def _draw(self):
        self.delete("all")
        
        width = self.winfo_width()
        height = self.winfo_height()
        
        if width < 50 or height < 20:
            return
        
        # Calculate percentage
        percent = (self.used / self.total) * 100
        
        # Choose color based on usage
        if percent < 50:
            color = '#6a9955'  # Green
        elif percent < 80:
            color = '#dcdcaa'  # Yellow
        else:
            color = '#f44747'  # Red
        
        # Draw background
        bar_height = 20
        bar_y = (height - bar_height) // 2
        self.create_rectangle(0, bar_y, width, bar_y + bar_height, fill='#3c3c3c', outline='#555')
        
        # Draw filled portion
        filled_width = int((self.used / self.total) * width)
        if filled_width > 0:
            self.create_rectangle(0, bar_y, filled_width, bar_y + bar_height, fill=color, outline='')
        
        # Draw text
        text = f"{self.label}: {self._format_size(self.used)} / {self._format_size(self.total)} ({percent:.1f}%)"
        self.create_text(width // 2, height // 2, text=text,
                        font=('Consolas', 9, 'bold'), fill='white')
    
    def _format_size(self, size: int) -> str:
        if size >= 1024 * 1024:
            return f"{size / (1024 * 1024):.1f}M"
        elif size >= 1024:
            return f"{size / 1024:.1f}K"
        else:
            return f"{size}B"


class MapAnalyzerGUI:
    """Simple GUI for the map file analyzer"""
    
    def __init__(self):
        self.root = tk.Tk()
        self.root.title("Map File Address Analyzer")
        self.root.geometry("1000x700")
        self.root.minsize(800, 600)
        
        # Dark theme colors
        self.root.configure(bg='#1e1e1e')
        
        self.parser: Optional[MapFileParser] = None
        self.map_file_path = tk.StringVar()
        
        self._setup_styles()
        self._create_widgets()
        self._auto_find_map_file()
    
    def _setup_styles(self):
        """Setup ttk styles for dark theme"""
        style = ttk.Style()
        style.theme_use('clam')
        
        # Configure dark theme colors
        style.configure('TFrame', background='#1e1e1e')
        style.configure('TLabelframe', background='#1e1e1e', foreground='#d4d4d4')
        style.configure('TLabelframe.Label', background='#1e1e1e', foreground='#d4d4d4')
        style.configure('TLabel', background='#1e1e1e', foreground='#d4d4d4')
        style.configure('TButton', background='#3c3c3c', foreground='#d4d4d4')
        style.configure('TEntry', fieldbackground='#3c3c3c', foreground='#d4d4d4')
        style.configure('TNotebook', background='#1e1e1e')
        style.configure('TNotebook.Tab', background='#2d2d2d', foreground='#d4d4d4', padding=[10, 5])
        style.map('TNotebook.Tab', background=[('selected', '#1e1e1e')])
        style.configure('Treeview', background='#1e1e1e', foreground='#d4d4d4', 
                       fieldbackground='#1e1e1e', rowheight=22)
        style.configure('Treeview.Heading', background='#3c3c3c', foreground='#d4d4d4')
    
    def _create_widgets(self):
        """Create GUI widgets"""
        # Main frame
        main_frame = ttk.Frame(self.root, padding="10")
        main_frame.pack(fill=tk.BOTH, expand=True)
        
        # Map file selection
        file_frame = ttk.LabelFrame(main_frame, text="Map File", padding="5")
        file_frame.pack(fill=tk.X, pady=(0, 10))
        
        ttk.Entry(file_frame, textvariable=self.map_file_path, width=70).pack(side=tk.LEFT, fill=tk.X, expand=True, padx=(0, 5))
        ttk.Button(file_frame, text="Browse...", command=self._browse_map_file).pack(side=tk.LEFT, padx=(0, 5))
        ttk.Button(file_frame, text="Load", command=self._load_map_file).pack(side=tk.LEFT)
        
        # Status label
        self.status_var = tk.StringVar(value="No map file loaded")
        ttk.Label(main_frame, textvariable=self.status_var, foreground="gray").pack(anchor=tk.W, pady=(0, 5))
        
        # Create notebook for tabs
        self.notebook = ttk.Notebook(main_frame)
        self.notebook.pack(fill=tk.BOTH, expand=True)
        
        # Create tabs
        self._create_address_lookup_tab()
        self._create_storage_analysis_tab()
        self._create_object_details_tab()
    
    def _create_address_lookup_tab(self):
        """Create the address lookup tab"""
        tab = ttk.Frame(self.notebook)
        self.notebook.add(tab, text="Address Lookup")
        
        # Address input
        addr_frame = ttk.LabelFrame(tab, text="Address Lookup", padding="5")
        addr_frame.pack(fill=tk.X, pady=5, padx=5)
        
        ttk.Label(addr_frame, text="Address (hex):").pack(side=tk.LEFT, padx=(0, 5))
        self.addr_entry = ttk.Entry(addr_frame, width=20)
        self.addr_entry.pack(side=tk.LEFT, padx=(0, 5))
        self.addr_entry.bind('<Return>', lambda e: self._lookup_address())
        
        ttk.Button(addr_frame, text="Lookup", command=self._lookup_address).pack(side=tk.LEFT, padx=(0, 5))
        ttk.Button(addr_frame, text="Clear", command=self._clear_results).pack(side=tk.LEFT)
        
        # Create PanedWindow for resizable Results and History sections
        paned = tk.PanedWindow(tab, orient=tk.VERTICAL, sashrelief=tk.RAISED, 
                               sashwidth=6, bg='#3c3c3c')
        paned.pack(fill=tk.BOTH, expand=True, pady=5, padx=5)
        
        # Results frame (top pane)
        result_frame = ttk.LabelFrame(paned, text="Results", padding="5")
        
        # Create text widget with scrollbar
        text_frame = ttk.Frame(result_frame)
        text_frame.pack(fill=tk.BOTH, expand=True)
        
        scrollbar = ttk.Scrollbar(text_frame)
        scrollbar.pack(side=tk.RIGHT, fill=tk.Y)
        
        self.result_text = tk.Text(text_frame, wrap=tk.WORD, yscrollcommand=scrollbar.set, 
                                   font=('Consolas', 10), bg='#1e1e1e', fg='#d4d4d4',
                                   insertbackground='white')
        self.result_text.pack(fill=tk.BOTH, expand=True)
        scrollbar.config(command=self.result_text.yview)
        
        # Configure tags for colored output
        self.result_text.tag_configure('header', foreground='#569cd6', font=('Consolas', 10, 'bold'))
        self.result_text.tag_configure('value', foreground='#ce9178')
        self.result_text.tag_configure('address', foreground='#b5cea8')
        self.result_text.tag_configure('function', foreground='#dcdcaa')
        self.result_text.tag_configure('error', foreground='#f44747')
        self.result_text.tag_configure('success', foreground='#6a9955')
        
        paned.add(result_frame, minsize=150, stretch="always")
        
        # History frame (bottom pane) - resizable
        history_frame = ttk.LabelFrame(paned, text="Search History (double-click to re-search)", padding="5")
        
        # History listbox with scrollbar
        history_container = ttk.Frame(history_frame)
        history_container.pack(fill=tk.BOTH, expand=True)
        
        self.history_listbox = tk.Listbox(history_container, font=('Consolas', 10),
                                          bg='#1e1e1e', fg='#d4d4d4', selectbackground='#3c3c3c')
        history_vsb = ttk.Scrollbar(history_container, orient="vertical", command=self.history_listbox.yview)
        self.history_listbox.configure(yscrollcommand=history_vsb.set)
        
        self.history_listbox.pack(side=tk.LEFT, fill=tk.BOTH, expand=True)
        history_vsb.pack(side=tk.RIGHT, fill=tk.Y)
        self.history_listbox.bind('<Double-1>', self._on_history_select)
        
        paned.add(history_frame, minsize=120, stretch="always")
    
    def _create_storage_analysis_tab(self):
        """Create the storage analysis tab with Flash and RAM analysis"""
        tab = ttk.Frame(self.notebook)
        self.notebook.add(tab, text="Storage Analysis")
        
        # Create sub-notebook for Flash/RAM tabs
        storage_notebook = ttk.Notebook(tab)
        storage_notebook.pack(fill=tk.BOTH, expand=True, pady=5, padx=5)
        
        # ========== Flash Analysis Tab ==========
        flash_tab = ttk.Frame(storage_notebook)
        storage_notebook.add(flash_tab, text="Flash Analysis")
        
        # Flash usage bar
        flash_usage_frame = ttk.LabelFrame(flash_tab, text="Flash Usage", padding="5")
        flash_usage_frame.pack(fill=tk.X, pady=5, padx=5)
        
        self.flash_bar = UsageBar(flash_usage_frame, height=35, bg='#1e1e1e', highlightthickness=0)
        self.flash_bar.pack(fill=tk.X, pady=2)
        
        # Flash summary (moved to top)
        flash_summary_frame = ttk.LabelFrame(flash_tab, text="Flash Summary", padding="5")
        flash_summary_frame.pack(fill=tk.X, pady=5, padx=5)
        
        self.flash_summary_text = tk.Text(flash_summary_frame, height=3, font=('Consolas', 9),
                                          bg='#1e1e1e', fg='#d4d4d4', wrap=tk.WORD)
        self.flash_summary_text.pack(fill=tk.X)
        
        # Flash sub-notebook for section-specific tabs
        flash_sections_notebook = ttk.Notebook(flash_tab)
        flash_sections_notebook.pack(fill=tk.BOTH, expand=True, pady=5, padx=5)
        
        # -- Flash Overview Tab --
        flash_overview_tab = ttk.Frame(flash_sections_notebook)
        flash_sections_notebook.add(flash_overview_tab, text="Overview")
        
        flash_overview_content = ttk.Frame(flash_overview_tab)
        flash_overview_content.pack(fill=tk.BOTH, expand=True, pady=5, padx=5)
        
        # Flash section pie chart
        flash_pie_frame = ttk.LabelFrame(flash_overview_content, text="Section Breakdown", padding="5")
        flash_pie_frame.pack(side=tk.LEFT, fill=tk.BOTH, padx=(0, 5))
        
        self.flash_pie = PieChart(flash_pie_frame, width=280, height=220, bg='#1e1e1e', highlightthickness=0)
        self.flash_pie.pack(fill=tk.BOTH, expand=True)
        
        # Flash contributors treeview
        flash_tree_frame = ttk.LabelFrame(flash_overview_content, text="All Flash Contributors (double-click for details)", padding="5")
        flash_tree_frame.pack(side=tk.LEFT, fill=tk.BOTH, expand=True, padx=(5, 0))
        
        flash_tree_container = ttk.Frame(flash_tree_frame)
        flash_tree_container.pack(fill=tk.BOTH, expand=True)
        
        flash_columns = ('name', 'total', 'text', 'rodata', 'data')
        self.flash_tree = ttk.Treeview(flash_tree_container, columns=flash_columns, show='headings', height=10)
        
        self.flash_tree.heading('name', text='Object File')
        self.flash_tree.heading('total', text='Total')
        self.flash_tree.heading('text', text='.text')
        self.flash_tree.heading('rodata', text='.rodata')
        self.flash_tree.heading('data', text='.data')
        
        self.flash_tree.column('name', width=200, minwidth=150)
        self.flash_tree.column('total', width=70, minwidth=50, anchor='e')
        self.flash_tree.column('text', width=70, minwidth=50, anchor='e')
        self.flash_tree.column('rodata', width=70, minwidth=50, anchor='e')
        self.flash_tree.column('data', width=70, minwidth=50, anchor='e')
        
        flash_vsb = ttk.Scrollbar(flash_tree_container, orient="vertical", command=self.flash_tree.yview)
        self.flash_tree.configure(yscrollcommand=flash_vsb.set)
        
        self.flash_tree.pack(side=tk.LEFT, fill=tk.BOTH, expand=True)
        flash_vsb.pack(side=tk.RIGHT, fill=tk.Y)
        
        self.flash_tree.bind('<Double-1>', lambda e: self._show_object_symbols_from_tree(self.flash_tree))
        
        # -- .text Section Tab --
        text_tab = ttk.Frame(flash_sections_notebook)
        flash_sections_notebook.add(text_tab, text=".text (Code)")
        
        text_content = ttk.Frame(text_tab)
        text_content.pack(fill=tk.BOTH, expand=True, pady=5, padx=5)
        
        text_pie_frame = ttk.LabelFrame(text_content, text=".text Section by Object", padding="5")
        text_pie_frame.pack(side=tk.LEFT, fill=tk.BOTH, padx=(0, 5))
        
        self.text_pie = PieChart(text_pie_frame, width=300, height=250, bg='#1e1e1e', highlightthickness=0)
        self.text_pie.pack(fill=tk.BOTH, expand=True)
        
        text_tree_frame = ttk.LabelFrame(text_content, text=".text Contributors (double-click for details)", padding="5")
        text_tree_frame.pack(side=tk.LEFT, fill=tk.BOTH, expand=True, padx=(5, 0))
        
        text_tree_container = ttk.Frame(text_tree_frame)
        text_tree_container.pack(fill=tk.BOTH, expand=True)
        
        self.text_tree = ttk.Treeview(text_tree_container, columns=('name', 'size', 'percent'), show='headings', height=12)
        self.text_tree.heading('name', text='Object File')
        self.text_tree.heading('size', text='Size')
        self.text_tree.heading('percent', text='%')
        self.text_tree.column('name', width=250, minwidth=150)
        self.text_tree.column('size', width=80, minwidth=60, anchor='e')
        self.text_tree.column('percent', width=60, minwidth=40, anchor='e')
        
        text_vsb = ttk.Scrollbar(text_tree_container, orient="vertical", command=self.text_tree.yview)
        self.text_tree.configure(yscrollcommand=text_vsb.set)
        self.text_tree.pack(side=tk.LEFT, fill=tk.BOTH, expand=True)
        text_vsb.pack(side=tk.RIGHT, fill=tk.Y)
        self.text_tree.bind('<Double-1>', lambda e: self._show_object_symbols_from_tree(self.text_tree))
        
        # -- .rodata Section Tab --
        rodata_tab = ttk.Frame(flash_sections_notebook)
        flash_sections_notebook.add(rodata_tab, text=".rodata (Constants)")
        
        rodata_content = ttk.Frame(rodata_tab)
        rodata_content.pack(fill=tk.BOTH, expand=True, pady=5, padx=5)
        
        rodata_pie_frame = ttk.LabelFrame(rodata_content, text=".rodata Section by Object", padding="5")
        rodata_pie_frame.pack(side=tk.LEFT, fill=tk.BOTH, padx=(0, 5))
        
        self.rodata_pie = PieChart(rodata_pie_frame, width=300, height=250, bg='#1e1e1e', highlightthickness=0)
        self.rodata_pie.pack(fill=tk.BOTH, expand=True)
        
        rodata_tree_frame = ttk.LabelFrame(rodata_content, text=".rodata Contributors (double-click for details)", padding="5")
        rodata_tree_frame.pack(side=tk.LEFT, fill=tk.BOTH, expand=True, padx=(5, 0))
        
        rodata_tree_container = ttk.Frame(rodata_tree_frame)
        rodata_tree_container.pack(fill=tk.BOTH, expand=True)
        
        self.rodata_tree = ttk.Treeview(rodata_tree_container, columns=('name', 'size', 'percent'), show='headings', height=12)
        self.rodata_tree.heading('name', text='Object File')
        self.rodata_tree.heading('size', text='Size')
        self.rodata_tree.heading('percent', text='%')
        self.rodata_tree.column('name', width=250, minwidth=150)
        self.rodata_tree.column('size', width=80, minwidth=60, anchor='e')
        self.rodata_tree.column('percent', width=60, minwidth=40, anchor='e')
        
        rodata_vsb = ttk.Scrollbar(rodata_tree_container, orient="vertical", command=self.rodata_tree.yview)
        self.rodata_tree.configure(yscrollcommand=rodata_vsb.set)
        self.rodata_tree.pack(side=tk.LEFT, fill=tk.BOTH, expand=True)
        rodata_vsb.pack(side=tk.RIGHT, fill=tk.Y)
        self.rodata_tree.bind('<Double-1>', lambda e: self._show_object_symbols_from_tree(self.rodata_tree))
        
        # -- .data Section Tab (Flash part - initial values) --
        data_flash_tab = ttk.Frame(flash_sections_notebook)
        flash_sections_notebook.add(data_flash_tab, text=".data (Init Values)")
        
        data_flash_content = ttk.Frame(data_flash_tab)
        data_flash_content.pack(fill=tk.BOTH, expand=True, pady=5, padx=5)
        
        data_flash_pie_frame = ttk.LabelFrame(data_flash_content, text=".data Section by Object", padding="5")
        data_flash_pie_frame.pack(side=tk.LEFT, fill=tk.BOTH, padx=(0, 5))
        
        self.data_flash_pie = PieChart(data_flash_pie_frame, width=300, height=250, bg='#1e1e1e', highlightthickness=0)
        self.data_flash_pie.pack(fill=tk.BOTH, expand=True)
        
        data_flash_tree_frame = ttk.LabelFrame(data_flash_content, text=".data Contributors (double-click for details)", padding="5")
        data_flash_tree_frame.pack(side=tk.LEFT, fill=tk.BOTH, expand=True, padx=(5, 0))
        
        data_flash_tree_container = ttk.Frame(data_flash_tree_frame)
        data_flash_tree_container.pack(fill=tk.BOTH, expand=True)
        
        self.data_flash_tree = ttk.Treeview(data_flash_tree_container, columns=('name', 'size', 'percent'), show='headings', height=12)
        self.data_flash_tree.heading('name', text='Object File')
        self.data_flash_tree.heading('size', text='Size')
        self.data_flash_tree.heading('percent', text='%')
        self.data_flash_tree.column('name', width=250, minwidth=150)
        self.data_flash_tree.column('size', width=80, minwidth=60, anchor='e')
        self.data_flash_tree.column('percent', width=60, minwidth=40, anchor='e')
        
        data_flash_vsb = ttk.Scrollbar(data_flash_tree_container, orient="vertical", command=self.data_flash_tree.yview)
        self.data_flash_tree.configure(yscrollcommand=data_flash_vsb.set)
        self.data_flash_tree.pack(side=tk.LEFT, fill=tk.BOTH, expand=True)
        data_flash_vsb.pack(side=tk.RIGHT, fill=tk.Y)
        self.data_flash_tree.bind('<Double-1>', lambda e: self._show_object_symbols_from_tree(self.data_flash_tree))
        
        # ========== RAM Analysis Tab ==========
        ram_tab = ttk.Frame(storage_notebook)
        storage_notebook.add(ram_tab, text="RAM Analysis")
        
        # RAM usage bar
        ram_usage_frame = ttk.LabelFrame(ram_tab, text="RAM Usage", padding="5")
        ram_usage_frame.pack(fill=tk.X, pady=5, padx=5)
        
        self.ram_bar = UsageBar(ram_usage_frame, height=35, bg='#1e1e1e', highlightthickness=0)
        self.ram_bar.pack(fill=tk.X, pady=2)
        
        # RAM summary (moved to top)
        ram_summary_frame = ttk.LabelFrame(ram_tab, text="RAM Summary", padding="5")
        ram_summary_frame.pack(fill=tk.X, pady=5, padx=5)
        
        self.ram_summary_text = tk.Text(ram_summary_frame, height=3, font=('Consolas', 9),
                                        bg='#1e1e1e', fg='#d4d4d4', wrap=tk.WORD)
        self.ram_summary_text.pack(fill=tk.X)
        
        # RAM sub-notebook for section-specific tabs
        ram_sections_notebook = ttk.Notebook(ram_tab)
        ram_sections_notebook.pack(fill=tk.BOTH, expand=True, pady=5, padx=5)
        
        # -- RAM Overview Tab --
        ram_overview_tab = ttk.Frame(ram_sections_notebook)
        ram_sections_notebook.add(ram_overview_tab, text="Overview")
        
        ram_overview_content = ttk.Frame(ram_overview_tab)
        ram_overview_content.pack(fill=tk.BOTH, expand=True, pady=5, padx=5)
        
        # RAM section pie chart
        ram_pie_frame = ttk.LabelFrame(ram_overview_content, text="Section Breakdown", padding="5")
        ram_pie_frame.pack(side=tk.LEFT, fill=tk.BOTH, padx=(0, 5))
        
        self.ram_pie = PieChart(ram_pie_frame, width=280, height=220, bg='#1e1e1e', highlightthickness=0)
        self.ram_pie.pack(fill=tk.BOTH, expand=True)
        
        # RAM contributors treeview
        ram_tree_frame = ttk.LabelFrame(ram_overview_content, text="All RAM Contributors (double-click for details)", padding="5")
        ram_tree_frame.pack(side=tk.LEFT, fill=tk.BOTH, expand=True, padx=(5, 0))
        
        ram_tree_container = ttk.Frame(ram_tree_frame)
        ram_tree_container.pack(fill=tk.BOTH, expand=True)
        
        ram_columns = ('name', 'total', 'data', 'bss')
        self.ram_tree = ttk.Treeview(ram_tree_container, columns=ram_columns, show='headings', height=10)
        
        self.ram_tree.heading('name', text='Object File')
        self.ram_tree.heading('total', text='Total')
        self.ram_tree.heading('data', text='.data')
        self.ram_tree.heading('bss', text='.bss')
        
        self.ram_tree.column('name', width=200, minwidth=150)
        self.ram_tree.column('total', width=80, minwidth=60, anchor='e')
        self.ram_tree.column('data', width=80, minwidth=60, anchor='e')
        self.ram_tree.column('bss', width=80, minwidth=60, anchor='e')
        
        ram_vsb = ttk.Scrollbar(ram_tree_container, orient="vertical", command=self.ram_tree.yview)
        self.ram_tree.configure(yscrollcommand=ram_vsb.set)
        
        self.ram_tree.pack(side=tk.LEFT, fill=tk.BOTH, expand=True)
        ram_vsb.pack(side=tk.RIGHT, fill=tk.Y)
        
        self.ram_tree.bind('<Double-1>', lambda e: self._show_object_symbols_from_tree(self.ram_tree))
        
        # -- .data Section Tab (RAM part) --
        data_ram_tab = ttk.Frame(ram_sections_notebook)
        ram_sections_notebook.add(data_ram_tab, text=".data (Initialized)")
        
        data_ram_content = ttk.Frame(data_ram_tab)
        data_ram_content.pack(fill=tk.BOTH, expand=True, pady=5, padx=5)
        
        data_ram_pie_frame = ttk.LabelFrame(data_ram_content, text=".data Section by Object", padding="5")
        data_ram_pie_frame.pack(side=tk.LEFT, fill=tk.BOTH, padx=(0, 5))
        
        self.data_ram_pie = PieChart(data_ram_pie_frame, width=300, height=250, bg='#1e1e1e', highlightthickness=0)
        self.data_ram_pie.pack(fill=tk.BOTH, expand=True)
        
        data_ram_tree_frame = ttk.LabelFrame(data_ram_content, text=".data Contributors (double-click for details)", padding="5")
        data_ram_tree_frame.pack(side=tk.LEFT, fill=tk.BOTH, expand=True, padx=(5, 0))
        
        data_ram_tree_container = ttk.Frame(data_ram_tree_frame)
        data_ram_tree_container.pack(fill=tk.BOTH, expand=True)
        
        self.data_ram_tree = ttk.Treeview(data_ram_tree_container, columns=('name', 'size', 'percent'), show='headings', height=12)
        self.data_ram_tree.heading('name', text='Object File')
        self.data_ram_tree.heading('size', text='Size')
        self.data_ram_tree.heading('percent', text='%')
        self.data_ram_tree.column('name', width=250, minwidth=150)
        self.data_ram_tree.column('size', width=80, minwidth=60, anchor='e')
        self.data_ram_tree.column('percent', width=60, minwidth=40, anchor='e')
        
        data_ram_vsb = ttk.Scrollbar(data_ram_tree_container, orient="vertical", command=self.data_ram_tree.yview)
        self.data_ram_tree.configure(yscrollcommand=data_ram_vsb.set)
        self.data_ram_tree.pack(side=tk.LEFT, fill=tk.BOTH, expand=True)
        data_ram_vsb.pack(side=tk.RIGHT, fill=tk.Y)
        self.data_ram_tree.bind('<Double-1>', lambda e: self._show_object_symbols_from_tree(self.data_ram_tree))
        
        # -- .bss Section Tab --
        bss_tab = ttk.Frame(ram_sections_notebook)
        ram_sections_notebook.add(bss_tab, text=".bss (Zero-Init)")
        
        bss_content = ttk.Frame(bss_tab)
        bss_content.pack(fill=tk.BOTH, expand=True, pady=5, padx=5)
        
        bss_pie_frame = ttk.LabelFrame(bss_content, text=".bss Section by Object", padding="5")
        bss_pie_frame.pack(side=tk.LEFT, fill=tk.BOTH, padx=(0, 5))
        
        self.bss_pie = PieChart(bss_pie_frame, width=300, height=250, bg='#1e1e1e', highlightthickness=0)
        self.bss_pie.pack(fill=tk.BOTH, expand=True)
        
        bss_tree_frame = ttk.LabelFrame(bss_content, text=".bss Contributors (double-click for details)", padding="5")
        bss_tree_frame.pack(side=tk.LEFT, fill=tk.BOTH, expand=True, padx=(5, 0))
        
        bss_tree_container = ttk.Frame(bss_tree_frame)
        bss_tree_container.pack(fill=tk.BOTH, expand=True)
        
        self.bss_tree = ttk.Treeview(bss_tree_container, columns=('name', 'size', 'percent'), show='headings', height=12)
        self.bss_tree.heading('name', text='Object File')
        self.bss_tree.heading('size', text='Size')
        self.bss_tree.heading('percent', text='%')
        self.bss_tree.column('name', width=250, minwidth=150)
        self.bss_tree.column('size', width=80, minwidth=60, anchor='e')
        self.bss_tree.column('percent', width=60, minwidth=40, anchor='e')
        
        bss_vsb = ttk.Scrollbar(bss_tree_container, orient="vertical", command=self.bss_tree.yview)
        self.bss_tree.configure(yscrollcommand=bss_vsb.set)
        self.bss_tree.pack(side=tk.LEFT, fill=tk.BOTH, expand=True)
        bss_vsb.pack(side=tk.RIGHT, fill=tk.Y)
        self.bss_tree.bind('<Double-1>', lambda e: self._show_object_symbols_from_tree(self.bss_tree))
    
    def _create_object_details_tab(self):
        """Create the object details tab with treeview"""
        tab = ttk.Frame(self.notebook)
        self.notebook.add(tab, text="Object Details")
        
        # Filter frame
        filter_frame = ttk.Frame(tab)
        filter_frame.pack(fill=tk.X, pady=5, padx=5)
        
        ttk.Label(filter_frame, text="Sort by:").pack(side=tk.LEFT, padx=(0, 5))
        self.sort_var = tk.StringVar(value='total')
        sort_combo = ttk.Combobox(filter_frame, textvariable=self.sort_var, 
                                  values=['total', 'flash', 'ram', 'text', 'data', 'bss', 'rodata'],
                                  state='readonly', width=10)
        sort_combo.pack(side=tk.LEFT, padx=(0, 10))
        sort_combo.bind('<<ComboboxSelected>>', lambda e: self._update_object_tree())
        
        ttk.Label(filter_frame, text="Filter:").pack(side=tk.LEFT, padx=(0, 5))
        self.filter_var = tk.StringVar()
        self.filter_var.trace('w', lambda *args: self._update_object_tree())
        ttk.Entry(filter_frame, textvariable=self.filter_var, width=30).pack(side=tk.LEFT, padx=(0, 10))
        
        ttk.Button(filter_frame, text="Export CSV", command=self._export_csv).pack(side=tk.RIGHT)
        
        # Treeview
        tree_frame = ttk.Frame(tab)
        tree_frame.pack(fill=tk.BOTH, expand=True, pady=5, padx=5)
        
        columns = ('name', 'total', 'flash', 'ram', 'text', 'rodata', 'data', 'bss')
        self.object_tree = ttk.Treeview(tree_frame, columns=columns, show='headings')
        
        # Define headings
        self.object_tree.heading('name', text='Object File', command=lambda: self._sort_tree('name'))
        self.object_tree.heading('total', text='Total', command=lambda: self._sort_tree('total'))
        self.object_tree.heading('flash', text='Flash', command=lambda: self._sort_tree('flash'))
        self.object_tree.heading('ram', text='RAM', command=lambda: self._sort_tree('ram'))
        self.object_tree.heading('text', text='.text', command=lambda: self._sort_tree('text'))
        self.object_tree.heading('rodata', text='.rodata', command=lambda: self._sort_tree('rodata'))
        self.object_tree.heading('data', text='.data', command=lambda: self._sort_tree('data'))
        self.object_tree.heading('bss', text='.bss', command=lambda: self._sort_tree('bss'))
        
        # Define columns
        self.object_tree.column('name', width=200, minwidth=150)
        self.object_tree.column('total', width=80, minwidth=60, anchor='e')
        self.object_tree.column('flash', width=80, minwidth=60, anchor='e')
        self.object_tree.column('ram', width=80, minwidth=60, anchor='e')
        self.object_tree.column('text', width=80, minwidth=60, anchor='e')
        self.object_tree.column('rodata', width=80, minwidth=60, anchor='e')
        self.object_tree.column('data', width=80, minwidth=60, anchor='e')
        self.object_tree.column('bss', width=80, minwidth=60, anchor='e')
        
        # Scrollbars
        vsb = ttk.Scrollbar(tree_frame, orient="vertical", command=self.object_tree.yview)
        hsb = ttk.Scrollbar(tree_frame, orient="horizontal", command=self.object_tree.xview)
        self.object_tree.configure(yscrollcommand=vsb.set, xscrollcommand=hsb.set)
        
        self.object_tree.grid(row=0, column=0, sticky='nsew')
        vsb.grid(row=0, column=1, sticky='ns')
        hsb.grid(row=1, column=0, sticky='ew')
        
        tree_frame.grid_rowconfigure(0, weight=1)
        tree_frame.grid_columnconfigure(0, weight=1)
        
        # Bind double-click to show symbol details
        self.object_tree.bind('<Double-1>', self._show_object_symbols)
    
    def _auto_find_map_file(self):
        """Try to automatically find the map file in build directory"""
        script_dir = os.path.dirname(os.path.abspath(__file__))
        project_root = os.path.dirname(script_dir)
        
        # Common map file locations
        possible_paths = [
            os.path.join(project_root, 'build', 'Debug', 'Vispek-Multi-Spectral-Liquid-Meter.map'),
            os.path.join(project_root, 'build', 'Release', 'Vispek-Multi-Spectral-Liquid-Meter.map'),
            os.path.join(project_root, 'build', 'Vispek-Multi-Spectral-Liquid-Meter.map'),
        ]
        
        for path in possible_paths:
            if os.path.exists(path):
                self.map_file_path.set(path)
                self._load_map_file()
                break
    
    def _browse_map_file(self):
        """Open file dialog to select map file"""
        filename = filedialog.askopenfilename(
            title="Select Map File",
            filetypes=[("Map files", "*.map"), ("All files", "*.*")]
        )
        if filename:
            self.map_file_path.set(filename)
            self._load_map_file()
    
    def _load_map_file(self):
        """Load and parse the map file"""
        path = self.map_file_path.get()
        if not path:
            messagebox.showerror("Error", "Please select a map file")
            return
        
        try:
            self.parser = MapFileParser(path)
            self.status_var.set(f"Loaded: {len(self.parser.symbols)} symbols from {os.path.basename(path)}")
            self._append_result(f"✓ Successfully loaded map file\n", 'success')
            self._append_result(f"  Found {len(self.parser.symbols)} symbols\n\n", 'value')
            
            # Update storage analysis
            self._update_storage_analysis()
            self._update_object_tree()
            
        except Exception as e:
            self.parser = None
            self.status_var.set("Failed to load map file")
            messagebox.showerror("Error", f"Failed to load map file:\n{str(e)}")
    
    def _update_storage_analysis(self):
        """Update storage analysis charts and data"""
        if not self.parser:
            return
        
        # Update Flash analysis
        self._update_flash_analysis()
        
        # Update RAM analysis
        self._update_ram_analysis()
    
    def _update_flash_analysis(self):
        """Update Flash analysis tab"""
        if not self.parser:
            return
        
        # Update flash usage bar
        self.flash_bar.set_usage(self.parser.flash_size, self.parser.flash_length, "Flash")
        
        # Update flash section pie chart (what's in Flash: .text + .rodata + .data initial values)
        flash_data = [
            ('.text (code)', self.parser.sections['.text'].total_size),
            ('.rodata (constants)', self.parser.sections['.rodata'].total_size),
            ('.data (init values)', self.parser.sections['.data'].total_size),
        ]
        self.flash_pie.set_data(flash_data, "Flash Contents")
        
        # Update flash contributors treeview (all objects sorted by flash size)
        for item in self.flash_tree.get_children():
            self.flash_tree.delete(item)
        
        all_flash_objects = self.parser.get_top_objects_by_size(len(self.parser.object_files), 'flash')
        for obj in all_flash_objects:
            if obj.flash_size > 0:  # Only show objects with flash usage
                self.flash_tree.insert('', 'end', values=(
                    obj.name,
                    self._format_size(obj.flash_size),
                    self._format_size(obj.text_size),
                    self._format_size(obj.rodata_size),
                    self._format_size(obj.data_size)
                ))
        
        # Update flash summary
        self.flash_summary_text.delete(1.0, tk.END)
        text_size = self.parser.sections['.text'].total_size
        rodata_size = self.parser.sections['.rodata'].total_size
        data_size = self.parser.sections['.data'].total_size
        flash_used = self.parser.flash_size
        flash_total = self.parser.flash_length
        flash_free = flash_total - flash_used
        
        flash_pct = (flash_used / flash_total * 100) if flash_total > 0 else 0
        text_pct = (text_size / flash_used * 100) if flash_used > 0 else 0
        rodata_pct = (rodata_size / flash_used * 100) if flash_used > 0 else 0
        data_pct = (data_size / flash_used * 100) if flash_used > 0 else 0
        
        flash_summary = f"""Flash: {self._format_size(flash_used)} / {self._format_size(flash_total)} ({flash_pct:.1f}% used, {self._format_size(flash_free)} free)
  .text: {self._format_size(text_size)} ({text_pct:.1f}%)  |  .rodata: {self._format_size(rodata_size)} ({rodata_pct:.1f}%)  |  .data: {self._format_size(data_size)} ({data_pct:.1f}%)"""
        self.flash_summary_text.insert(1.0, flash_summary)
        
        # Update section-specific pie charts and treeviews
        self._update_section_tab('.text', text_size, self.text_pie, self.text_tree, 'text')
        self._update_section_tab('.rodata', rodata_size, self.rodata_pie, self.rodata_tree, 'rodata')
        self._update_section_tab('.data', data_size, self.data_flash_pie, self.data_flash_tree, 'data')
    
    def _update_section_tab(self, section_name, total_size, pie_chart, tree_view, sort_key):
        """Update a section-specific tab with pie chart and treeview"""
        if not self.parser:
            return
        
        # Clear treeview
        for item in tree_view.get_children():
            tree_view.delete(item)
        
        # Get objects sorted by this section
        objects = self.parser.get_top_objects_by_size(len(self.parser.object_files), sort_key)
        
        # Build pie chart data and populate treeview
        pie_data = []
        all_data = []  # Store all data for "Others" breakdown
        others_size = 0
        count = 0
        max_slices = 10  # Show top 10 items in pie chart, rest go to "Others"
        
        for obj in objects:
            size = getattr(obj, f"{sort_key}_size", 0)
            if size > 0:
                pct = (size / total_size * 100) if total_size > 0 else 0
                tree_view.insert('', 'end', values=(
                    obj.name,
                    self._format_size(size),
                    f"{pct:.1f}%"
                ))
                
                # Store all data for "Others" breakdown
                all_data.append((obj.name, size))
                
                # Top items get individual slices, rest go to "Others"
                if count < max_slices:
                    pie_data.append((obj.name, size))
                else:
                    others_size += size
                count += 1
        
        if others_size > 0:
            pie_data.append(('Others', others_size))
        
        if pie_data:
            pie_chart.set_data(pie_data, f"{section_name} by Object", all_data)
    
    def _update_ram_analysis(self):
        """Update RAM analysis tab"""
        if not self.parser:
            return
        
        # Update RAM usage bar
        self.ram_bar.set_usage(self.parser.ram_size, self.parser.ram_length, "RAM")
        
        # Update RAM section pie chart (what's in RAM: .data + .bss)
        ram_data = [
            ('.data (initialized)', self.parser.sections['.data'].total_size),
            ('.bss (zero-init)', self.parser.sections['.bss'].total_size),
        ]
        self.ram_pie.set_data(ram_data, "RAM Contents")
        
        # Update RAM contributors treeview (all objects sorted by ram size)
        for item in self.ram_tree.get_children():
            self.ram_tree.delete(item)
        
        all_ram_objects = self.parser.get_top_objects_by_size(len(self.parser.object_files), 'ram')
        for obj in all_ram_objects:
            if obj.ram_size > 0:  # Only show objects with RAM usage
                self.ram_tree.insert('', 'end', values=(
                    obj.name,
                    self._format_size(obj.ram_size),
                    self._format_size(obj.data_size),
                    self._format_size(obj.bss_size)
                ))
        
        # Update RAM summary
        self.ram_summary_text.delete(1.0, tk.END)
        data_size = self.parser.sections['.data'].total_size
        bss_size = self.parser.sections['.bss'].total_size
        ram_used = self.parser.ram_size
        ram_total = self.parser.ram_length
        ram_free = ram_total - ram_used
        
        ram_pct = (ram_used / ram_total * 100) if ram_total > 0 else 0
        data_pct = (data_size / ram_used * 100) if ram_used > 0 else 0
        bss_pct = (bss_size / ram_used * 100) if ram_used > 0 else 0
        
        ram_summary = f"""RAM: {self._format_size(ram_used)} / {self._format_size(ram_total)} ({ram_pct:.1f}% used, {self._format_size(ram_free)} free)
  .data: {self._format_size(data_size)} ({data_pct:.1f}%)  |  .bss: {self._format_size(bss_size)} ({bss_pct:.1f}%)"""
        self.ram_summary_text.insert(1.0, ram_summary)
        
        # Update section-specific pie charts and treeviews
        self._update_section_tab('.data', data_size, self.data_ram_pie, self.data_ram_tree, 'data')
        self._update_section_tab('.bss', bss_size, self.bss_pie, self.bss_tree, 'bss')
    
    def _show_object_symbols_from_tree(self, tree):
        """Show symbols for selected object file from any treeview"""
        selection = tree.selection()
        if not selection or not self.parser:
            return
        
        item = tree.item(selection[0])
        obj_name = item['values'][0]
        self._show_symbols_popup(obj_name)
    
    def _update_object_tree(self):
        """Update the object details treeview"""
        if not self.parser:
            return
        
        # Clear existing items
        for item in self.object_tree.get_children():
            self.object_tree.delete(item)
        
        # Get sorted objects
        sort_by = self.sort_var.get()
        objects = self.parser.get_top_objects_by_size(len(self.parser.object_files), sort_by)
        
        # Apply filter
        filter_text = self.filter_var.get().lower()
        if filter_text:
            objects = [obj for obj in objects if filter_text in obj.name.lower()]
        
        # Add to treeview
        for obj in objects:
            self.object_tree.insert('', 'end', values=(
                obj.name,
                self._format_size(obj.total_size),
                self._format_size(obj.flash_size),
                self._format_size(obj.ram_size),
                self._format_size(obj.text_size),
                self._format_size(obj.rodata_size),
                self._format_size(obj.data_size),
                self._format_size(obj.bss_size)
            ))
    
    def _sort_tree(self, column):
        """Sort treeview by column"""
        self.sort_var.set(column if column != 'name' else 'total')
        self._update_object_tree()
    
    def _show_object_symbols(self, event):
        """Show symbols for selected object file from Object Details tab"""
        selection = self.object_tree.selection()
        if not selection or not self.parser:
            return
        
        item = self.object_tree.item(selection[0])
        obj_name = item['values'][0]
        self._show_symbols_popup(obj_name)
    
    def _show_symbols_popup(self, obj_name: str):
        """Show symbols popup for a given object file with section tabs"""
        if not self.parser:
            return
        
        # Find symbols for this object
        symbols = [s for s in self.parser.symbols if os.path.basename(s.source_file) == obj_name]
        
        if not symbols:
            messagebox.showinfo("No Symbols", f"No symbols found for {obj_name}")
            return
        
        # Categorize symbols by section type
        text_symbols = [s for s in symbols if '.text' in s.section.lower()]
        rodata_symbols = [s for s in symbols if '.rodata' in s.section.lower()]
        data_symbols = [s for s in symbols if '.data' in s.section.lower() and '.rodata' not in s.section.lower()]
        bss_symbols = [s for s in symbols if '.bss' in s.section.lower()]
        
        # Calculate totals
        total_size = sum(s.size for s in symbols)
        text_size = sum(s.size for s in text_symbols)
        rodata_size = sum(s.size for s in rodata_symbols)
        data_size = sum(s.size for s in data_symbols)
        bss_size = sum(s.size for s in bss_symbols)
        
        # Create popup window - larger and resizable
        popup = tk.Toplevel(self.root)
        popup.title(f"Symbols in {obj_name}")
        popup.geometry("950x650")
        popup.minsize(700, 500)
        popup.configure(bg='#1e1e1e')
        
        # Summary frame at top
        summary_frame = ttk.Frame(popup)
        summary_frame.pack(fill=tk.X, padx=10, pady=10)
        
        summary_text = f"Total: {self._format_size(total_size)}  |  "
        summary_text += f".text: {self._format_size(text_size)}  |  "
        summary_text += f".rodata: {self._format_size(rodata_size)}  |  "
        summary_text += f".data: {self._format_size(data_size)}  |  "
        summary_text += f".bss: {self._format_size(bss_size)}  |  "
        summary_text += f"Symbols: {len(symbols)}"
        
        ttk.Label(summary_frame, text=summary_text, font=('Consolas', 10, 'bold')).pack(anchor='w')
        
        # Create notebook for section tabs
        notebook = ttk.Notebook(popup)
        notebook.pack(fill=tk.BOTH, expand=True, padx=10, pady=(0, 10))
        
        # Helper function to create a section tab
        def create_section_tab(parent, section_name, section_symbols, section_size):
            tab = ttk.Frame(parent)
            
            # Section summary
            summary = ttk.Frame(tab)
            summary.pack(fill=tk.X, padx=5, pady=5)
            
            count = len(section_symbols)
            ttk.Label(summary, text=f"{section_name}: {self._format_size(section_size)} ({count} symbols)", 
                     font=('Consolas', 9, 'bold')).pack(anchor='w')
            
            # Create treeview
            tree_frame = ttk.Frame(tab)
            tree_frame.pack(fill=tk.BOTH, expand=True, padx=5, pady=5)
            
            columns = ('name', 'section', 'size', 'address')
            tree = ttk.Treeview(tree_frame, columns=columns, show='headings')
            
            tree.heading('name', text='Symbol Name')
            tree.heading('section', text='Full Section')
            tree.heading('size', text='Size')
            tree.heading('address', text='Address')
            
            tree.column('name', width=350, minwidth=200)
            tree.column('section', width=250, minwidth=150)
            tree.column('size', width=80, minwidth=60, anchor='e')
            tree.column('address', width=100, minwidth=80, anchor='e')
            
            vsb = ttk.Scrollbar(tree_frame, orient="vertical", command=tree.yview)
            hsb = ttk.Scrollbar(tree_frame, orient="horizontal", command=tree.xview)
            tree.configure(yscrollcommand=vsb.set, xscrollcommand=hsb.set)
            
            tree.grid(row=0, column=0, sticky='nsew')
            vsb.grid(row=0, column=1, sticky='ns')
            hsb.grid(row=1, column=0, sticky='ew')
            
            tree_frame.grid_rowconfigure(0, weight=1)
            tree_frame.grid_columnconfigure(0, weight=1)
            
            # Sort symbols by size descending
            section_symbols.sort(key=lambda x: x.size, reverse=True)
            
            for symbol in section_symbols:
                tree.insert('', 'end', values=(
                    symbol.name,
                    symbol.section,
                    self._format_size(symbol.size),
                    f"0x{symbol.address:08X}"
                ))
            
            return tab
        
        # Create "All" tab first
        all_tab = ttk.Frame(notebook)
        notebook.add(all_tab, text=f"All ({len(symbols)})")
        
        # All symbols summary
        all_summary = ttk.Frame(all_tab)
        all_summary.pack(fill=tk.X, padx=5, pady=5)
        ttk.Label(all_summary, text=f"All Sections: {self._format_size(total_size)} ({len(symbols)} symbols)", 
                 font=('Consolas', 9, 'bold')).pack(anchor='w')
        
        # All symbols treeview
        all_tree_frame = ttk.Frame(all_tab)
        all_tree_frame.pack(fill=tk.BOTH, expand=True, padx=5, pady=5)
        
        all_columns = ('name', 'section', 'size', 'address')
        all_tree = ttk.Treeview(all_tree_frame, columns=all_columns, show='headings')
        
        all_tree.heading('name', text='Symbol Name')
        all_tree.heading('section', text='Section')
        all_tree.heading('size', text='Size')
        all_tree.heading('address', text='Address')
        
        all_tree.column('name', width=350, minwidth=200)
        all_tree.column('section', width=250, minwidth=150)
        all_tree.column('size', width=80, minwidth=60, anchor='e')
        all_tree.column('address', width=100, minwidth=80, anchor='e')
        
        all_vsb = ttk.Scrollbar(all_tree_frame, orient="vertical", command=all_tree.yview)
        all_hsb = ttk.Scrollbar(all_tree_frame, orient="horizontal", command=all_tree.xview)
        all_tree.configure(yscrollcommand=all_vsb.set, xscrollcommand=all_hsb.set)
        
        all_tree.grid(row=0, column=0, sticky='nsew')
        all_vsb.grid(row=0, column=1, sticky='ns')
        all_hsb.grid(row=1, column=0, sticky='ew')
        
        all_tree_frame.grid_rowconfigure(0, weight=1)
        all_tree_frame.grid_columnconfigure(0, weight=1)
        
        # Sort all symbols by size descending
        symbols.sort(key=lambda x: x.size, reverse=True)
        for symbol in symbols:
            all_tree.insert('', 'end', values=(
                symbol.name,
                symbol.section,
                self._format_size(symbol.size),
                f"0x{symbol.address:08X}"
            ))
        
        # Create section-specific tabs (only if they have symbols)
        if text_symbols:
            text_tab = create_section_tab(notebook, ".text (Code)", text_symbols, text_size)
            notebook.add(text_tab, text=f".text ({len(text_symbols)})")
        
        if rodata_symbols:
            rodata_tab = create_section_tab(notebook, ".rodata (Constants)", rodata_symbols, rodata_size)
            notebook.add(rodata_tab, text=f".rodata ({len(rodata_symbols)})")
        
        if data_symbols:
            data_tab = create_section_tab(notebook, ".data (Initialized)", data_symbols, data_size)
            notebook.add(data_tab, text=f".data ({len(data_symbols)})")
        
        if bss_symbols:
            bss_tab = create_section_tab(notebook, ".bss (Zero-Init)", bss_symbols, bss_size)
            notebook.add(bss_tab, text=f".bss ({len(bss_symbols)})")
        
        # Close button
        ttk.Button(popup, text="Close", command=popup.destroy).pack(pady=(0, 10))
    
    def _export_csv(self):
        """Export object details to CSV"""
        if not self.parser:
            messagebox.showwarning("Warning", "No map file loaded")
            return
        
        filename = filedialog.asksaveasfilename(
            title="Export to CSV",
            defaultextension=".csv",
            filetypes=[("CSV files", "*.csv"), ("All files", "*.*")]
        )
        
        if not filename:
            return
        
        try:
            with open(filename, 'w', encoding='utf-8') as f:
                # Header
                f.write("Object File,Total,Flash,RAM,.text,.rodata,.data,.bss\n")
                
                # Data
                for obj in self.parser.object_files.values():
                    f.write(f"{obj.name},{obj.total_size},{obj.flash_size},{obj.ram_size},"
                           f"{obj.text_size},{obj.rodata_size},{obj.data_size},{obj.bss_size}\n")
            
            messagebox.showinfo("Success", f"Exported to {filename}")
        except Exception as e:
            messagebox.showerror("Error", f"Failed to export: {str(e)}")
    
    def _format_size(self, size: int) -> str:
        """Format size in human readable format"""
        if size >= 1024 * 1024:
            return f"{size / (1024 * 1024):.1f}M"
        elif size >= 1024:
            return f"{size / 1024:.1f}K"
        else:
            return f"{size}B"
    
    def _lookup_address(self):
        """Look up the function at the entered address"""
        if not self.parser:
            messagebox.showwarning("Warning", "Please load a map file first")
            return
        
        addr_str = self.addr_entry.get().strip()
        if not addr_str:
            return
        
        # Parse address (support with or without 0x prefix)
        try:
            if addr_str.lower().startswith('0x'):
                address = int(addr_str, 16)
            else:
                address = int(addr_str, 16)
        except ValueError:
            self._append_result(f"✗ Invalid address format: {addr_str}\n", 'error')
            return
        
        # Add to history
        history_entry = f"0x{address:08X}"
        if history_entry not in self.history_listbox.get(0, tk.END):
            self.history_listbox.insert(0, history_entry)
            if self.history_listbox.size() > 20:
                self.history_listbox.delete(20, tk.END)
        
        # Find symbol
        symbol = self.parser.find_symbol_at_address(address)
        
        self._append_result("=" * 60 + "\n", 'header')
        self._append_result(f"Address Lookup: ", 'header')
        self._append_result(f"0x{address:08X}\n", 'address')
        self._append_result("=" * 60 + "\n\n", 'header')
        
        if symbol:
            offset = address - symbol.address
            self._append_result("Function:       ", 'header')
            self._append_result(f"{symbol.name}\n", 'function')
            self._append_result("Start Address:  ", 'header')
            self._append_result(f"0x{symbol.address:08X}\n", 'address')
            self._append_result("End Address:    ", 'header')
            self._append_result(f"0x{symbol.address + symbol.size:08X}\n", 'address')
            self._append_result("Size:           ", 'header')
            self._append_result(f"0x{symbol.size:X} ({symbol.size} bytes)\n", 'value')
            self._append_result("Offset:         ", 'header')
            self._append_result(f"0x{offset:X} ({offset} bytes into function)\n", 'value')
            self._append_result("Section:        ", 'header')
            self._append_result(f"{symbol.section}\n", 'value')
            self._append_result("Source:         ", 'header')
            self._append_result(f"{symbol.source_file}\n", 'value')
        else:
            # Try to find nearest symbol
            nearest = self.parser.find_nearest_symbol(address)
            self._append_result("✗ No exact match found\n", 'error')
            if nearest:
                self._append_result("\nNearest symbol before this address:\n", 'header')
                self._append_result("Function:       ", 'header')
                self._append_result(f"{nearest.name}\n", 'function')
                self._append_result("Address:        ", 'header')
                self._append_result(f"0x{nearest.address:08X}\n", 'address')
                self._append_result("Distance:       ", 'header')
                self._append_result(f"{address - nearest.address} bytes after function end\n", 'value')
        
        self._append_result("\n")
        self.result_text.see(tk.END)
    
    def _append_result(self, text: str, tag: str = None):
        """Append text to results with optional tag"""
        self.result_text.insert(tk.END, text, tag)
    
    def _clear_results(self):
        """Clear the results text"""
        self.result_text.delete(1.0, tk.END)
    
    def _on_history_select(self, event):
        """Handle double-click on history item"""
        selection = self.history_listbox.curselection()
        if selection:
            addr = self.history_listbox.get(selection[0])
            self.addr_entry.delete(0, tk.END)
            self.addr_entry.insert(0, addr)
            self._lookup_address()
    
    def run(self):
        """Start the GUI main loop"""
        self.root.mainloop()


def main():
    app = MapAnalyzerGUI()
    app.run()


if __name__ == "__main__":
    main()
