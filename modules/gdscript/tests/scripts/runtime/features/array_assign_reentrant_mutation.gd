class Mutator:
	var source: Array
	var rid_value: RID
	var should_mutate: bool
	var resize_to: int

	func _init(p_source: Array, p_rid_value: RID, p_should_mutate: bool = false, p_resize_to: int = -1) -> void:
		source = p_source
		rid_value = p_rid_value
		should_mutate = p_should_mutate
		resize_to = p_resize_to

	func get_rid() -> RID:
		if should_mutate:
			source.clear()
			if resize_to >= 0:
				@warning_ignore("return_value_discarded")
				source.resize(resize_to)
		return rid_value


func test():
	var source_clear: Array = []
	source_clear.push_back(Mutator.new(source_clear, rid_from_int64(1), true))
	source_clear.push_back(Mutator.new(source_clear, rid_from_int64(2)))

	var target_clear: Array[RID] = []
	target_clear.assign(source_clear)
	print(target_clear.size(), " ", target_clear[0].get_id(), " ", target_clear[1].get_id())
	print(source_clear.size())

	var source_resize: Array = []
	source_resize.push_back(Mutator.new(source_resize, rid_from_int64(3), true, 64))
	source_resize.push_back(Mutator.new(source_resize, rid_from_int64(4)))

	var target_resize: Array[RID] = []
	target_resize.assign(source_resize)
	print(target_resize.size(), " ", target_resize[0].get_id(), " ", target_resize[1].get_id())
	print(source_resize.size())
