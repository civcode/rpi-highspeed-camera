"""Movable sensor readout window for the hscam OV5647 experimental modes.

Source-to-source transform applied by generate.py (rev2). It adds V4L2
subdev ``set_selection`` for ``V4L2_SEL_TGT_CROP`` so that userspace can
place the readout window of an hscam mode by its top-left corner, in the
usual V4L2 native pixel-array coordinates. The window size is fixed by the
mode (output size x 4 for the 4x-subsampled hscam modes). Every format
change resets the window to the default, which is centred on the active
pixel array. Stock modes keep their fixed crop; set_selection returns it
unchanged. The window cannot change while streaming (-EBUSY).

Register mapping (from the stock VGA/full modes, ISP offsets 16/6):
  crop.left = X_ADDR_START + 16, crop.top = Y_ADDR_START + 6.
X start/end (0x3800..0x3805) move together, keeping the mode's window width.
Y start (0x3802/3) moves; Y end (0x3806/7) either stays at the mode's fixed
value (legacy raspiraw --top behaviour, used by the 128/64/32 modes) or
moves with a fixed window height (640x240 mode).

This is research code. Positions are nominal from register programming;
the physical geometry still needs checking on a structured target.
"""
import re

# The struct fields are zero for stock modes, which marks them as fixed.
MODE_FIELDS = '''\
\t/* hscam: movable readout window; hscam_win_cols == 0 means fixed. */
\tunsigned int\t\t\thscam_win_cols;
\tunsigned int\t\t\thscam_win_rows;
\tunsigned int\t\t\thscam_y_end;
'''

SENSOR_FIELDS = '''\
\t/* hscam: ACTIVE readout window, applied at stream on. */
\tstruct v4l2_rect\t\thscam_crop;
\tbool\t\t\t\thscam_streaming;
'''

HELPERS = r'''
/*
 * hscam research switches for the Bayer sampling of the hscam modes, read at
 * each stream on (/sys/module/ov5647/parameters, root-writable). Defaults keep
 * the mode tables. Only 4x subsampling patterns are accepted, so output size,
 * crop metadata and timing registers do not change.
 */
static int hscam_x_inc;
module_param(hscam_x_inc, int, 0644);
MODULE_PARM_DESC(hscam_x_inc, "0x3814 for hscam modes: 0 = table, or 0x17/0x71/0x35/0x53");
static int hscam_y_inc;
module_param(hscam_y_inc, int, 0644);
MODULE_PARM_DESC(hscam_y_inc, "0x3815 for hscam modes: 0 = table, or 0x17/0x71/0x35/0x53");
static int hscam_bin = -1;
module_param(hscam_bin, int, 0644);
MODULE_PARM_DESC(hscam_bin, "hscam modes: -1 = table, else bit0 = vertical binning (0x3820 bit0), bit1 = horizontal binning (0x3821 bit0)");

static bool ov5647_hscam_valid_inc(int v)
{
	return v == 0x17 || v == 0x71 || v == 0x35 || v == 0x53;
}

static int ov5647_hscam_set_bit0(struct v4l2_subdev *sd, u16 reg, bool on)
{
	u8 val;
	int ret = ov5647_read(sd, reg, &val);

	if (ret)
		return ret;
	return ov5647_write(sd, reg, on ? (val | 1) : (val & ~1));
}

static int ov5647_hscam_write_sampling(struct v4l2_subdev *sd)
{
	struct i2c_client *client = v4l2_get_subdevdata(sd);
	int x_inc = READ_ONCE(hscam_x_inc);
	int y_inc = READ_ONCE(hscam_y_inc);
	int bin = READ_ONCE(hscam_bin);
	int ret = 0;

	if (x_inc && !ov5647_hscam_valid_inc(x_inc)) {
		dev_warn(&client->dev, "hscam_x_inc %#x ignored\n", x_inc);
		x_inc = 0;
	}
	if (y_inc && !ov5647_hscam_valid_inc(y_inc)) {
		dev_warn(&client->dev, "hscam_y_inc %#x ignored\n", y_inc);
		y_inc = 0;
	}
	if (bin < -1 || bin > 3) {
		dev_warn(&client->dev, "hscam_bin %d ignored\n", bin);
		bin = -1;
	}
	if (x_inc)
		ret = ov5647_write(sd, 0x3814, x_inc);
	if (!ret && y_inc)
		ret = ov5647_write(sd, 0x3815, y_inc);
	if (!ret && bin >= 0)
		ret = ov5647_hscam_set_bit0(sd, 0x3820, bin & 1);
	if (!ret && bin >= 0)
		ret = ov5647_hscam_set_bit0(sd, 0x3821, bin & 2);
	if (!ret && (x_inc || y_inc || bin >= 0))
		dev_info(&client->dev, "hscam sampling: x_inc %#x y_inc %#x bin %d (0 / -1 = table)\n",
			 x_inc, y_inc, bin);
	return ret;
}

/* hscam: movable readout window helpers (research code, see window_offset.py). */
static void ov5647_hscam_clamp_crop(const struct ov5647_mode *mode,
				    struct v4l2_rect *r)
{
	s32 max_left, max_top;

	if (!mode->hscam_win_cols) {
		*r = mode->crop;
		return;
	}

	r->width = mode->crop.width;
	r->height = mode->crop.height;

	/* Inside the active pixel array... */
	max_left = OV5647_PIXEL_ARRAY_LEFT + OV5647_PIXEL_ARRAY_WIDTH -
		   r->width;
	max_top = OV5647_PIXEL_ARRAY_TOP + OV5647_PIXEL_ARRAY_HEIGHT -
		  r->height;
	/* ...and the register window inside the native array. */
	max_left = min_t(s32, max_left, OV5647_PIXEL_ARRAY_LEFT +
			 OV5647_NATIVE_WIDTH - mode->hscam_win_cols);
	if (mode->hscam_win_rows)
		max_top = min_t(s32, max_top, OV5647_PIXEL_ARRAY_TOP +
				OV5647_NATIVE_HEIGHT - mode->hscam_win_rows);
	else
		max_top = min_t(s32, max_top,
				(s32)mode->hscam_y_end + 1 - (s32)r->height);

	/* Even offsets keep the Bayer order of the output. */
	r->left = clamp_t(s32, r->left, OV5647_PIXEL_ARRAY_LEFT, max_left) & ~1;
	r->top = clamp_t(s32, r->top, OV5647_PIXEL_ARRAY_TOP, max_top) & ~1;
}

static void ov5647_hscam_default_crop(const struct ov5647_mode *mode,
				      struct v4l2_rect *r)
{
	*r = mode->crop;
	if (!mode->hscam_win_cols)
		return;

	/* Centred on the active pixel array. */
	r->left = OV5647_PIXEL_ARRAY_LEFT +
		  (OV5647_PIXEL_ARRAY_WIDTH - mode->crop.width) / 2;
	r->top = OV5647_PIXEL_ARRAY_TOP +
		 (OV5647_PIXEL_ARRAY_HEIGHT - mode->crop.height) / 2;
	ov5647_hscam_clamp_crop(mode, r);
}

/* Programs window and sampling in software standby, after the mode list. */
static int ov5647_hscam_write_window(struct v4l2_subdev *sd)
{
	struct ov5647 *sensor = to_sensor(sd);
	const struct ov5647_mode *mode = sensor->mode;
	u16 x, y, y_end;
	int ret;

	if (!mode->hscam_win_cols)
		return 0;

	x = sensor->hscam_crop.left - OV5647_PIXEL_ARRAY_LEFT;
	y = sensor->hscam_crop.top - OV5647_PIXEL_ARRAY_TOP;
	y_end = mode->hscam_win_rows ? y + mode->hscam_win_rows - 1 :
				       mode->hscam_y_end;

	ret = ov5647_write(sd, OV5647_SW_STANDBY, 0x00);
	if (!ret)
		ret = ov5647_hscam_write_sampling(sd);
	if (!ret)
		ret = ov5647_write16(sd, 0x3800, x);
	if (!ret)
		ret = ov5647_write16(sd, 0x3804, x + mode->hscam_win_cols - 1);
	if (!ret)
		ret = ov5647_write16(sd, 0x3802, y);
	if (!ret)
		ret = ov5647_write16(sd, 0x3806, y_end);
	if (!ret)
		ret = ov5647_write(sd, OV5647_SW_STANDBY, 0x01);
	return ret;
}

'''

SET_MODE_CALL = '''\
\tret = ov5647_hscam_write_window(sd);
\tif (ret < 0) {
\t\tdev_err(&client->dev, "write hscam readout window error\\n");
\t\treturn ret;
\t}

'''

SET_SELECTION = r'''
static int ov5647_set_selection(struct v4l2_subdev *sd,
				struct v4l2_subdev_state *sd_state,
				struct v4l2_subdev_selection *sel)
{
	struct ov5647 *sensor = to_sensor(sd);
	const struct v4l2_mbus_framefmt *fmt;
	const struct ov5647_mode *mode;
	struct v4l2_rect r = sel->r;
	int ret = 0;

	if (sel->target != V4L2_SEL_TGT_CROP || sel->pad != 0)
		return -EINVAL;

	mutex_lock(&sensor->lock);
	if (sel->which == V4L2_SUBDEV_FORMAT_TRY) {
		fmt = v4l2_subdev_state_get_format(sd_state, sel->pad);
		mode = v4l2_find_nearest_size(ov5647_modes,
					      ARRAY_SIZE(ov5647_modes),
					      format.width, format.height,
					      fmt->width, fmt->height);
		ov5647_hscam_clamp_crop(mode, &r);
		*v4l2_subdev_state_get_crop(sd_state, sel->pad) = r;
	} else if (sensor->hscam_streaming) {
		ret = -EBUSY;
	} else {
		ov5647_hscam_clamp_crop(sensor->mode, &r);
		sensor->hscam_crop = r;
	}
	if (!ret)
		sel->r = r;
	mutex_unlock(&sensor->lock);

	return ret;
}

'''


def _replace_once(source, old, new, what):
    count = source.count(old)
    if count != 1:
        raise ValueError(f'window offset: expected one {what}, found {count}')
    return source.replace(old, new, 1)


def _insert_before_once(source, anchor, text, what):
    return _replace_once(source, anchor, text + anchor, what)


def _insert_after_once(source, anchor, text, what):
    return _replace_once(source, anchor, anchor + text, what)


def _close_struct(source, name, fields):
    """Insert fields before the closing brace of 'struct <name> {'."""
    pattern = re.compile(rf'(?ms)^struct {name} \{{\n.*?(?=^\}};)')
    matches = pattern.findall(source)
    if len(matches) != 1:
        raise ValueError(f'window offset: expected one struct {name}')
    return pattern.sub(lambda m: m.group(0) + fields, source, count=1)


def mode_window_fields(win_cols, win_rows, y_end):
    """Designated initialisers for a movable hscam mode table entry."""
    return (f'\t\t.hscam_win_cols = {win_cols}, .hscam_win_rows = {win_rows},'
            f' .hscam_y_end = {y_end:#06x},\n')


def add_window_offset(source):
    """Return driver source with the movable window. Pure text transform."""
    if 'ov5647_hscam_clamp_crop' in source:
        raise ValueError('window offset already present')
    source = _close_struct(source, 'ov5647_mode', MODE_FIELDS)
    source = _close_struct(source, 'ov5647', SENSOR_FIELDS)
    source = _insert_before_once(
        source, 'static int ov5647_set_mode(struct v4l2_subdev *sd)\n',
        HELPERS, 'ov5647_set_mode definition')
    source = _insert_after_once(
        source,
        '\t\tdev_err(&client->dev, "write sensor default regs error\\n");\n'
        '\t\treturn ret;\n\t}\n\n',
        SET_MODE_CALL, 'mode register list write')
    source = _replace_once(
        source, '\t\treturn &ov5647->mode->crop;\n',
        '\t\treturn &ov5647->hscam_crop;\n', 'ACTIVE crop return')
    source = _insert_after_once(
        source,
        'static int ov5647_s_stream(struct v4l2_subdev *sd, int enable)\n'
        '{\n'
        '\tstruct i2c_client *client = v4l2_get_subdevdata(sd);\n'
        '\tstruct ov5647 *sensor = to_sensor(sd);\n'
        '\tint ret;\n\n'
        '\tmutex_lock(&sensor->lock);\n',
        '\n\tsensor->hscam_streaming = enable;\n', 's_stream enable')
    source = _insert_after_once(
        source,
        '\t\t*v4l2_subdev_state_get_format(sd_state, format->pad) = mode->format;\n',
        '\t\tov5647_hscam_default_crop(mode,\n'
        '\t\t\tv4l2_subdev_state_get_crop(sd_state, format->pad));\n',
        'TRY format store')
    source = _insert_after_once(
        source, '\t\tsensor->mode = mode;\n',
        '\t\tov5647_hscam_default_crop(mode, &sensor->hscam_crop);\n',
        'ACTIVE mode store')
    source = _insert_before_once(
        source, 'static const struct v4l2_subdev_pad_ops ov5647_subdev_pad_ops',
        SET_SELECTION, 'pad ops table')
    source = _insert_after_once(
        source, '\t.get_selection\t\t= ov5647_get_selection,\n',
        '\t.set_selection\t\t= ov5647_set_selection,\n', 'get_selection op')
    source = _insert_after_once(
        source, '\tsensor->mode = OV5647_DEFAULT_MODE;\n',
        '\tov5647_hscam_default_crop(sensor->mode, &sensor->hscam_crop);\n',
        'probe default mode')
    return source
