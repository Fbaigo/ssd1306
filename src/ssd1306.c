/*!
 *  @file 	   ssd1306.c
 *  @brief     Firmware for SSD1306 OLED controller
 *  @details   Firmware functions for SSD1306, those include:
 *  		   Display initialization.
 *  		   Clear display screen.
 *  		   Clear selected page.
 *  		   Input ASCII text.
 *
 *  @author    Federico Baigorria
 *  @version   0.2.0
 *  @date      03-24-2020
 *  @copyright GNU Public License.
 */

#include "ssd1306.h"
#include "ssd_fonts.h"

/**
 * If the Co bit is set as logic “0”, the transmission of the following information will contain
 * data bytes only.
 * The D/C# bit determines the next data byte is acted as a command or a data. If the D/C# bit is
 * set to logic “0”, it defines the following data byte as a command else it's data to be stored at the GDDRAM
 *
 * Sends a control byte before each data/command byte. Control byte is formed as C0-D/C-000000 (0x80)
 */

///! Commands sent continuously.Packet: (Control byte - Command byte)
#define S1306_DISP_OFF				0x80,0xAE	///! Fundamental command. Set display off (sleep mode)
#define S1306_DISP_CLK_DIV_RATIO	0x80,0xD5 	///! Timing & Driving scheme. This is a double command (0xD5 Command + Data)
#define S1306_MULT_RATIO			0x80,0xA8	///! Hardware configuration. This is a double command (0xA8 Command + Data)
#define S1306_DISP_OFFSET 			0x80,0xD3	///! Hardware configuration. This is a double command (0xD3 Command + Data)
#define S1306_CHARGE_PUMP 			0x80,0x8D	///! Charge pump (special). This is a double command (0x8D Command + Data)
#define S1306_START_LINE_ADDR 		0x80,0x40	///! Hardware configuration. Set display RAM start line
#define S1306_START_PAGE_VAL		0x80,0xB0
#define S1306_MEM_ADDR_MODE 		0x80,0x20	///! Addressing setting. This is a double command (0x20 Command + Data)
#define S1306_PAGE_LOWER_COL 		0x80,0x00	///! Addressing setting. Set lower nibble of column start address. Only page addressing mode
#define S1306_PAGE_HIGHER_COL 		0x80,0x10	///! Addressing setting. Set higher nibble of column start address. Only page addressing mode
#define S1306_START_PAGE_ADDR		0x80,0xB0	///! Addressing setting. Set start page address at Page 0. Only page addressing mode
#define S1306_NORMAL_MODE 			0x80,0xA6	///! Fundamental command. Set display in normal mode (positive logic)
#define S1306_DISP_ALL_ON_DIS 		0x80,0xA4 	///! Fundamental command. Disable entire display ON, depends on RAM content
#define S1306_DISP_ALL_ON_EN 		0x80,0xA5 	///! Fundamental command. Forces the entire display ON, regardless of RAM content
#define S1306_SCROLL_EN				0x80,0x2F	///! Fundamental command. Enables scroll motion. Must be called after configuring the scroll setup (0x29/0x2A)
#define S1306_SCROLL_DIS			0x80,0x2E	///! Fundamental command. Disables scroll motion. RAM data needs to be rewritten
#define S1306_CONT_VERT_RH_SCROLL	0x29		///! Continuous vertical and right horizontal scroll
#define S1306_CONT_VERT_LH_SCROLL	0x2A		///! Continuous vertical and left horizontal scroll
#define S1306_CONT_HORZ_R_SCROLL	0x26		///! Continuous right horizontal scroll
#define S1306_CONT_HORZ_L_SCROLL	0x27		///! Continuous left horizontal scroll
#define S1306_SEGMNT_NO_REMAP 		0x80,0xA0	///! Hardware configuration. Column address 127 is mapped to SEG0
#define S1306_COM_SCAN_DIR 			0x80,0xC0	///! Hardware configuration. Normal mode
#define S1306_SET_COM_PINS 			0x80,0xDA	///! Hardware configuration. This is a double command (0xDA Command + Data)
#define S1306_CONTRAST_CTRL 		0x80,0x81	///! Fundamental command. This is a double command (0x81 Command + Data)
#define S1306_VCOM_DESELECT 		0x80,0xDB	///! Timing & Driving scheme. This is a double command (0xDB Command + Data)
#define S1306_PRECHARGE_PERIOD 		0x80,0xD9	///! Timing & Driving scheme. This is a double command (0xD9 Command + Data)
#define	S1306_DISP_ON				0x00,0xAF	///! Fundamental command. Set display on (in normal mode), last command sent (0x00)
#define S1306_NOP					0x00,0xE3	///! No operation command

///! Append for data packets (Continuosly sending data bytes)
#define	S1306_CMD_END_2RAM			0x40		///! End command transmision. Following bytes are data bytes to be stored at GDDRA
#define S1306_CMD_ONLY				0x00		///! End command transmision. Following bytes are command bytes

///! Separated command values

///! Command data value
#define S1306_DISP_CLK_RATIO_VAL	0x80,0x80	///! Follows S1306_DISP_CLK_DIV_RATIO command. Formal ratio value
#define	S1306_MULT_RATIO_VAL		0x80,0x3F	///! Follows S1306_MULT_RATIO command. Formal mux ratio
#define S1306_DISP_OFFSET_VAL		0x80,0x00	///! Follows S1306_DISP_OFFSET command. Formal vertical offset
#define S1306_CHARGE_PUMP_VAL		0x80,0x14	///! Follows S1306_CHARGE_PUMP command. Enables the charge pump (after disp on)
#define	S1306_SET_COM_PINS_VAL		0x80,0x02	///! Follows S1306_SET_COM_PINS command. Disable COM left/right remap. Alt com. config
#define S1306_CONTRAST_CTRL_VAL		0x80,0x7F	///! Follows S1306_CONTRAST_CTRL command. Formal contrast value, high values mean higher contrast
#define S1306_VCOM_DESELECT_VAL		0x80,0x20	///! Follows S1306_VCOM_DESELECT command. Vcomh deselect level
#define S1306_MEM_ADDR_MODE_VAL		0x80,0x02	///! Follows S1306_MEM_ADDR_MODE command. Page addressing mode
#define S1306_PRECHARGE_PERIOD_VAL	0x80,0x22	///! Follows S1306_PRECHARGE_PERIOD command. Phase periods.

#define SSD1306_STARTED				1

static void ssd1306_i2c_write(uint8_t *data, uint32_t bytes);
static void ssd1306_gddr_write(uint8_t pixel);

typedef struct {
	uint32_t slave_addr;
	uint32_t is_started;
	i2c_write_fn i2c_write;
	i2c_hw_init_fn i2c_hw_init;
} ssd1306_devt;

static ssd1306_devt ssd1306_device;

///! SSD1306 Init datagram transmission buffer. Configure according to users need
static uint8_t ssd1306_init_cfg[] = {
								S1306_DISP_OFF,
								S1306_DISP_CLK_DIV_RATIO,S1306_DISP_CLK_RATIO_VAL,
								S1306_MULT_RATIO,S1306_MULT_RATIO_VAL,
								S1306_DISP_OFFSET,S1306_DISP_OFFSET_VAL,
								S1306_CHARGE_PUMP,S1306_CHARGE_PUMP_VAL,
								S1306_START_LINE_ADDR,
								S1306_MEM_ADDR_MODE,S1306_MEM_ADDR_MODE_VAL,
								S1306_START_PAGE_ADDR,
								S1306_PAGE_LOWER_COL,
								S1306_PAGE_HIGHER_COL,
								S1306_NORMAL_MODE,
								S1306_DISP_ALL_ON_DIS,
								S1306_SEGMNT_NO_REMAP,
								S1306_COM_SCAN_DIR,
								S1306_SET_COM_PINS,S1306_SET_COM_PINS_VAL,
								S1306_CONTRAST_CTRL,S1306_CONTRAST_CTRL_VAL,
								S1306_VCOM_DESELECT,S1306_VCOM_DESELECT_VAL,
								S1306_DISP_ON};	///! Last command

/**
* @fn static void ssd1306_i2c_write(uint8_t *data, uint32_t bytes)
* @brief SSD1306 HAL I2C write function
* @details
* This is the SSD1306 I2C write function regardless of the hardware
*
* @warning
* This function must NOT be called by the end user
* ssd1306_device_startup() function must be called first so the SSD1306 device abstraction
* has a valid I2C write function
*
* @param data point to a buffer of I2C frames
* @param bytes number of bytes to be written
* @return void
*/
static void ssd1306_i2c_write(uint8_t *data, uint32_t bytes){
	ssd1306_device.i2c_write(
		ssd1306_device.slave_addr,
		data, 
		bytes
	);
}

/**
* @fn static void ssd1306_gddr_write(uint8_t pixel){
* @brief RAM's DATA writer function
* @details
* This function allows to write data to the graphic RAM in order to plot the screen
* The pixel argument is actually the column to be plot at a given row/page coordinate
* Since there are 8 pages and each page is 8 bits height we have a total of 64 bits of height
* In normal mode a '1' will turn ON the pixel and a '0' will turn it OFF
*
* For instance 0xFF will turn ON all 8 vertical pixels in a given row/page if the
* display is in page mode and normal mode
*
* @warning
* This function must NOT be called by the end user but
* must be use by graphic functions for plotting such as ssd1306_page_clear()
*
* @param pixel Column to be plot
* @return void
*/
static void ssd1306_gddr_write(uint8_t pixel){
	uint8_t data[] = {S1306_CMD_END_2RAM, pixel};
	ssd1306_i2c_write(data, sizeof(data)/sizeof(uint8_t));
}

/**
* @fn void ssd1306_device_startup(uint32_t const slave_addr, i2c_write_fn writer_fn, i2c_hw_init_fn hw_init_fn)
* @brief SSD1306 device initialization
* @details
* The SSD1306 device abstraction requires a slave address, an I2C writer function and an I2C hardware init function
* This function will send a series of default commands for initialization and these can be found in the ssd1306.h header file (ssd1306_init_cfg)
* @warning
* This is the first function to be called
* @return void
*/
void ssd1306_device_startup(uint32_t const slave_addr, i2c_write_fn writer_fn, i2c_hw_init_fn hw_init_fn){
	ssd1306_device.slave_addr = slave_addr;
	ssd1306_device.i2c_write = writer_fn;
	ssd1306_device.i2c_hw_init = hw_init_fn;
	ssd1306_device.is_started = !SSD1306_STARTED;

	ssd1306_device.i2c_hw_init();

	ssd1306_i2c_write(ssd1306_init_cfg, sizeof(ssd1306_init_cfg)/sizeof(uint8_t));

	///! TODO: Verify
	ssd1306_device.is_started = SSD1306_STARTED;
}

/**
* @fn static void ssd1306_print_ascii(uint8_t ascii_char)
* @brief Writes an ASCII character in the display
* @details 
* Since this is a full graphic display a text font is needed (see ssd1306_font[X][Y] in ssd_fonts.h)
* Index [X] is the ASCII character starting from 0x20 
* Index [Y] prints the pixel group (character's width)
* 
* The character's width sets the number of data bytes to be sent written in the ascii_packet packet array
* @param ascii_char ascii character to be print
* @return void
*/
void ssd1306_print_ascii(uint8_t ascii_char){
	uint8_t idx;
	uint8_t offset = (ascii_char - 0x20);
	uint8_t ascii_packet[SSD1306_FONT_CHAR_WIDTH + 1];

	ascii_packet[0] = S1306_CMD_END_2RAM;

	for(idx = 0; idx < SSD1306_FONT_CHAR_WIDTH; idx++){
		ascii_packet[idx + 1] = ssd1306_font[offset][idx];
	}

	ssd1306_i2c_write(ascii_packet, sizeof(ascii_packet)/sizeof(uint8_t));
}

/**
* @fn void ssd1306_set_page_offset(uint8_t page, uint8_t column_addr)
* @brief Sets the cursor at a new page address and a given X offset (column)
* @details 
* Column address is compound by two nibbles (first low then high) corresponding to 0 - 127.
* First nibble is 0x00 | low starting column address. (S1306_PAGE_LOWER_COL)
* Second nibble is 0x10 | high starting column address. (S1306_PAGE_HIGHER_COL)
* 
* @warning 
* Use this function only when the SSD1306 has been set to page mapping mode
*
* @param page page number
* @param column_addr offset in X axis
* @return void
*/
void ssd1306_set_page_offset(ssd1306_pages_t page, uint8_t column_addr){
	uint8_t data[] = {	
		S1306_START_PAGE_VAL | page,							///! Set new start page
		S1306_PAGE_LOWER_COL | (column_addr & 0x0F),			///! Set starting column low nibble
		S1306_PAGE_HIGHER_COL | ((column_addr & 0xF0) >> 4), 	///! Set starting column high nibble. End transmission.
		S1306_NOP
	};
	
	ssd1306_i2c_write(data, sizeof(data)/sizeof(uint8_t));
}

/**
* @fn void ssd1306_page_clear(ssd1306_pages page)
* @brief Clears a single page (all segments)

* @warning 
* Use this function only when the SSD1306 has been set to page mapping mode
* @param page Page index to be clear from 0 to S1306_MAX_PAGE - 1
* @return void
*/
void ssd1306_page_clear(ssd1306_pages_t page){
	///! SEG0 to SEG127
	uint8_t seg_idx;
	ssd1306_set_page_offset(page, 0x00);

	for(seg_idx = 0; seg_idx < S1306_MAX_SEGMENT; seg_idx++){
		ssd1306_gddr_write(0x00);
	}
}

/**
* @fn void ssd1306_display_clear(void)
* @brief Clears the entire screen and reset the offset cursor
* 
* @warning 
* Use this function only when the SSD1306 has been set to page mapping mode
* 
* @return void
*/
void ssd1306_display_clear(void){
	uint8_t page;

	for(page = 0; page < S1306_MAX_PAGE; page++){
		ssd1306_page_clear(page);
	}
	ssd1306_set_page_offset(S1306_PAGE0, 0);
}

/**
* @fn void ssd1306_display_off(void)
* @brief Turns off the display
* 
* @return void
*/
void ssd1306_display_off(void)
{
	uint8_t cmd_packet[] = {S1306_DISP_OFF};
	ssd1306_i2c_write(cmd_packet, sizeof(cmd_packet)/sizeof(uint8_t));
}

/**
* @fn void ssd1306_print_text(uint8_t *text, uint8_t en_page_change)
* @brief Prints a message
* @details
* Writes a given message to the OLED display.
* If enabled, after writing the maximum allowed number of characters per line it will
* automatically switch to the next page.
* 
* @warning
* Use this function only when the SSD1306 has been set to page mapping mode
* String text must be NULL terminated
* 
* @param text String to be printed
* @param en_page_change Page change enable flag 
* @return void
*/

void ssd1306_print_text(uint8_t *text, uint8_t en_page_change){
	uint8_t page = 0;
	uint8_t char_counter = 0;

	while(*text){
		if(*text == '\n'){
			page++; page %= S1306_MAX_PAGE;
			ssd1306_set_page_offset(page, 0x00);
			ssd1306_page_clear(page);
			text++;
			continue;
		}

		ssd1306_print_ascii(*text);
		text++;
		
		if(en_page_change && char_counter > SSD1306_FONT_MAXCHARS_LINE){
			char_counter = 0;
			page++; page %= S1306_MAX_PAGE;
			ssd1306_set_page_offset(page, 0x00);
			ssd1306_page_clear(page);
		}
		else {
			char_counter++;
		}
	}
}


/**
 * Tests
 */

/**
* @fn void ssd1306_display_all_on_test(void)
* @brief Turns the entire display ON
* @details
* Turns ON the entire display regardless of the RAM's DATA content
* Useful for testing the display integrity
*
* @return void
*/
void ssd1306_display_all_on_test(void){
	uint8_t cmd_packet[] = {S1306_DISP_ALL_ON_EN};
	ssd1306_i2c_write(cmd_packet, sizeof(cmd_packet)/sizeof(uint8_t));
}

/**
* @fn void ssd1306_display_resume(void)
* @brief Resets the display's driver mode
* @details
* Returns the display in its normal mode turning the driver ON and OFF
* depending on its RAM's DATA content
*
* @return void
*/
void ssd1306_display_resume(void){
	uint8_t cmd_packet[] = {S1306_DISP_ALL_ON_DIS};
	ssd1306_i2c_write(cmd_packet, sizeof(cmd_packet)/sizeof(uint8_t));
}

/**
 * Graphics
 */

/**
* @fn void ssd1306_scroll_enable(void)
* @brief Enables display's scroll motion
* @details
* Starts the motion of scrolling being only horizontal or vertical and horizontal.
* Only one scroll motion can be selected
*
* @return void
*/
void ssd1306_scroll_enable(void){
	uint8_t cmd_packet[] = {S1306_SCROLL_EN};
	ssd1306_i2c_write(cmd_packet, sizeof(cmd_packet)/sizeof(uint8_t));
}

/**
* @fn void ssd1306_inverse_display_mode(void)
* @brief Disables display's scroll motion
* @details
* Stops the scrolling motion. RAM's DATA must be rewritten or cleared.
*
* @return void
*/
void ssd1306_scroll_disable(void){
	uint8_t cmd_packet[] = {S1306_SCROLL_DIS};
	ssd1306_i2c_write(cmd_packet, sizeof(cmd_packet)/sizeof(uint8_t));
}

/**
* @fn void  ssd1306_vh_cont_scroll_setup(ssd1306_pages_t start_page, ssd1306_pages_t end_page, ssd1306_frame_int_t frame_int, uint8_t v_scroll_offs, ssd1306_horz_side_scroll_t h_scroll)
* @brief Configures the display in vertical and horizontal continuous scroll
* @details
* Configures the display in vertical and horizontal scroll motion. At every frame_int interval
* the RAM data will be scrolled 1 row and 1 column in the selected direction (h_scroll) being
* to the horizontal left or to the horizontal right. Vertical scroll is always up regardless of remap.
*
* The start and end of page scrolling limit the area in which RAM data is scrolled. Not the entire
* screen area must be scrolled.
*
* @warning
* There is no vertical continuous scroll. It will always scroll 1 column per frame frequency
* Scroll must be disabled before editing RAM with new data since it will corrupt it's content
*
* @param start_page 	Start of page scroll. Use ssd1306_pages_t type
* @param end_page 		End of page scroll. Use ssd1306_pages_t type
* @param frame_int 		Frame interval or update frequency. Use ssd1306_frame_int_t type
* @param v_scroll_offs	Vertical scroll offset
* @param h_scroll 		Horizontal scroll direction, can be left or right. Use ssd1306_horz_side_scroll_t type
* @return void
*/

void ssd1306_vh_cont_scroll_setup(ssd1306_pages_t start_page, ssd1306_pages_t end_page,
		ssd1306_frame_int_t frame_int, uint8_t v_scroll_offs, ssd1306_horz_side_scroll_t h_scroll)
{
	uint8_t dummy_byte = 0x00;
	uint8_t side_scroll_cmd;

	if(h_scroll == RH_SCROLL_EN)
		side_scroll_cmd = S1306_CONT_VERT_RH_SCROLL;
	else{
		side_scroll_cmd = S1306_CONT_VERT_LH_SCROLL;
	}

	uint8_t cmd_packet[] = {
			0x80,side_scroll_cmd,
			0x80,dummy_byte,
			0x80,start_page,
			0x80,(uint8_t) frame_int,
			0x80,end_page,
			0x80,v_scroll_offs,
	};
	ssd1306_i2c_write(cmd_packet, sizeof(cmd_packet)/sizeof(uint8_t));
}

/**
* @fn void  ssd1306_h_cont_scroll_setup(ssd1306_pages_t start_page, ssd1306_pages_t end_page, ssd1306_frame_int_t frame_int, ssd1306_horz_side_scroll_t h_scroll)
* @brief Configures the display in horizontal continuous scroll
* @details
* Configures the display in horizontal scroll motion. At every frame_int interval
* the RAM data will be scrolled 1 column in the selected direction (h_scroll) being
* to the horizontal left or to the horizontal right.
*
* The start and end of page scrolling limit the area in which RAM data is scrolled. Not the entire
* screen area must be scrolled.
*
* @warning
* Scroll must be disabled before editing RAM with new data since it will corrupt it's content
*
* @param start_page 	Start of page scroll. Use ssd1306_pages_t type
* @param end_page 		End of page scroll. Use ssd1306_pages_t type
* @param frame_int 		Frame interval or update frequency. Use ssd1306_frame_int_t type
* @param h_scroll 		Horizontal scroll direction, can be left or right. Use ssd1306_horz_side_scroll_t type
* @return void
*/
void ssd1306_h_cont_scroll_setup(ssd1306_pages_t start_page, ssd1306_pages_t end_page, ssd1306_frame_int_t frame_int, ssd1306_horz_side_scroll_t h_scroll){
	uint8_t side_scroll_cmd = (h_scroll == RH_SCROLL_EN) ? S1306_CONT_HORZ_R_SCROLL : S1306_CONT_HORZ_L_SCROLL;

	///! Hard coded values are dummy bytes
	uint8_t cmd_packet[] = {
			0x80,side_scroll_cmd,
			0x80,0x00,
			0x80,start_page,
			0x80,(uint8_t) frame_int,
			0x80, end_page,
			0x80,0x00,
			0x80,0xFF,
	};
	ssd1306_i2c_write(cmd_packet, sizeof(cmd_packet)/sizeof(uint8_t));
}

/**
* @fn void ssd1306_inverse_display_mode(void)
* @brief Inverts the display pixels "ON" state based on RAM's data content
* @details
* If inverse mode is set a '0' bit in RAM will turn "ON" a pixel and a '1' bit will turn it "OFF".
* This function is useful for inverting plots
*
* @return void
*/
void ssd1306_inverse_display_mode(){
	uint8_t cmd_packet[] = {
		0x80, 0xA7
	};
	ssd1306_i2c_write(cmd_packet, sizeof(cmd_packet)/sizeof(uint8_t));
}

/**
* @fn void ssd1306_normal_display_mode(void)
* @brief Resets the display pixels "ON" state based on RAM's data content
* @details
* If normal mode is set a '0' bit in RAM will turn "OFF" a pixel and a '1' bit will turn it "ON".
* This is the default behaviour
*
* @return void
*/
void ssd1306_normal_display_mode(){
	uint8_t cmd_packet[] = {
		0x80, 0xA6
	};
	ssd1306_i2c_write(cmd_packet, sizeof(cmd_packet)/sizeof(uint8_t));
}

///! Do not use for now
void ssd1306_set_v_addressing_mode(){
	uint8_t cmd_packet[] = {S1306_MEM_ADDR_MODE,
			0x80,0x01,
			0x80,0x21,
			0x80,0x00,
			0x80,0x7F,
			0x80,0x22,
			0x80,0x00,
			0x80,0x07
	};
	ssd1306_i2c_write(cmd_packet, sizeof(cmd_packet)/sizeof(uint8_t));
}

/*
 * Plots
 */

#if S1306_USING_FPU

/**
* @fn void ssd1306_static_horizontal_bar(uint8_t at_page, uint32_t x_start_loc, uint32_t x_bar_len, double percent_fill)
* @brief Prints a horizontal bar filled at a given percentage
* @details
* User can set a starting X offset and the bar's horizontal length. It will be filled
* to the selected percentage.
*
* @param at_page Page to be printed (equivalent to a row of 8 bits of height)
* @param x_start_loc Horizontal X offset to start printing the bar
* @param x_bar_len Bar's horizontal length
* @param percent_fill Bar's initial percentage
* @return void
*/

void ssd1306_static_horizontal_bar(ssd1306_pages_t at_page, uint32_t x_start_loc, uint32_t x_bar_len, double percent_fill){
	uint32_t x_loc, x_until_fill_loc;

	at_page = at_page > S1306_MAX_PAGE ? S1306_MAX_PAGE-1 : at_page;
	x_start_loc = x_start_loc > S1306_MAX_SEGMENT ? 0 : x_start_loc;
	percent_fill = percent_fill > 100 ? 50 : percent_fill;
	x_bar_len = x_bar_len > S1306_MAX_SEGMENT ? S1306_MAX_SEGMENT - 2 : x_bar_len;
	x_until_fill_loc = (x_bar_len / 100.0) * percent_fill;

	ssd1306_page_clear(at_page);
	ssd1306_set_page_offset(at_page, x_start_loc);

	///! Bar plot
	for(x_loc = 0; x_loc < x_bar_len - 1; x_loc++){
		if(x_loc == 0 ||
			x_loc == (x_bar_len - 2) ||
			(x_loc > 0 && x_loc < x_until_fill_loc))
		{
			ssd1306_gddr_write(0xFF);
		}
		else {
			ssd1306_gddr_write(0x81);
		}
	}
}

#endif

#if SSD1306_SYMBOLS_FONT

/**
* @fn ssd1306_print_symbol(ssd1306_symbols_t ssd_symbol, ssd1306_pages_t at_page, uint32_t x_loc)
* @brief Prints a symbol from ssd1306_symbols symbols array
* @details
* Select a symbol or add new ones in the ssd1306_symbols symbols array
*
* @param ssd_symbol Symbol to be printed
* @param at_page Page to be printed (equivalent to a row of 8 bits of height)
* @param x_loc Horizontal X location from printing the symbol
* @return void
*/

void ssd1306_print_symbol(ssd1306_symbols_t ssd_symbol, ssd1306_pages_t at_page, uint32_t x_loc){
	uint8_t idx;
	ssd_symbol = ssd_symbol > SYM_TOTAL ? SYM_NOSYMBOL : ssd_symbol;

	ssd1306_set_page_offset(at_page, x_loc);

	for(idx = 0; idx < SSD1306_FONT_SYMBOL_WIDTH; idx++){
		ssd1306_gddr_write(ssd1306_symbols[ssd_symbol][idx]);
	}
}

#endif
