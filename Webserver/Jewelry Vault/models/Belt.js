const mongoose = require('mongoose');

const beltSchema = new mongoose.Schema({
  boxCount: {
    type: Number,
    required: true,
    default: 0
  }
});

module.exports = mongoose.model('Belt', beltSchema);